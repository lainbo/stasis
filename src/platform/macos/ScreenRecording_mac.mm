#include "platform/ScreenRecording.h"

#include "platform/RecordingClock.h"
#include "platform/SoundMixer.h"
#include "platform/Translation.h"
#include "platform/macos/ScreenContent.h"

#include <QByteArray>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QImage>
#include <QScreen>
#include <QUrl>

#import <AVFoundation/AVFoundation.h>
#import <VideoToolbox/VideoToolbox.h>

#include <cmath>
#include <cstring>
#include <utility>
#include <vector>

namespace {

using stasis::platform::kKeyFrameSeconds;
using stasis::platform::kOpusBitRate;
using stasis::platform::tr;

// 画质从 0 到 1，再高时文件大很多，看不出更清楚。
constexpr double kVideoQuality = 0.6;
constexpr int kSampleRate = stasis::platform::SoundMixer::kSampleRate;
constexpr int kAacBitRate = 128000;
// 一个 Opus 数据包有 20 毫秒。
constexpr AVAudioFrameCount kOpusPacketFrames = 960;
// 声音送来得比画面晚，等这么久再混合，单位是秒。
constexpr double kSoundDelay = 0.5;
// RecordingClock 用纳秒。
constexpr CMTimeScale kNanoseconds = NSEC_PER_SEC;

qint64 toNanoseconds(CMTime time)
{
    return CMTimeConvertScale(time, kNanoseconds, kCMTimeRoundingMethod_Default).value;
}

qint64 now()
{
    return toNanoseconds(CMClockGetTime(CMClockGetHostTimeClock()));
}

// 混合时用的格式。
AVAudioFormat *mixFormat()
{
    return [[AVAudioFormat alloc] initStandardFormatWithSampleRate:kSampleRate channels:2];
}

// 电脑播放的声音，或者麦克风的声音。
struct SoundSource {
    // 把声音统一成 mixFormat()。
    AVAudioConverter *converter = nil;
    stasis::platform::SoundMixer::Source mixed;
};

// 把 input 交给 converter，返回得到的声音，还不够时返回 nil。input 用完以后设成 nil。
template <typename Buffer>
Buffer *convert(AVAudioConverter *converter, AVAudioPCMBuffer *__strong &input, Buffer *output)
{
    __block AVAudioPCMBuffer *pending = std::exchange(input, nil);
    const AVAudioConverterOutputStatus status =
        [converter convertToBuffer:output
                             error:nil
                withInputFromBlock:^AVAudioBuffer *(AVAudioPacketCount, AVAudioConverterInputStatus *inputStatus) {
                    AVAudioPCMBuffer *next = std::exchange(pending, nil);
                    *inputStatus = next ? AVAudioConverterInputStatus_HaveData : AVAudioConverterInputStatus_NoDataNow;
                    return next;
                }];
    return status == AVAudioConverterOutputStatus_HaveData ? output : nil;
}

// 录屏里的时间 time 是第几个声音样本。
qint64 toSamples(qint64 time)
{
    return std::llround(double(time) / kNanoseconds * kSampleRate);
}

} // namespace

// 收集屏幕和麦克风的数据，按固定的间隔送出画面。标明在主线程用的成员以外，都只在 queue 里读写。
@interface StasisRecorder : NSObject <SCStreamOutput, SCStreamDelegate>
- (instancetype)initWithOptions:(const stasis::platform::RecordingOptions &)options
                       handlers:(stasis::platform::RecordingHandlers)handlers;
// 以下几个在主线程调用。
- (void)startWithFilter:(SCContentFilter *)filter source:(CGRect)source;
- (void)stopWithReason:(QString)reason;
- (void)setPaused:(BOOL)paused;
- (void)finish:(std::function<void(const QString &)>)done;
- (void)cancel;
@end

@implementation StasisRecorder {
    stasis::platform::RecordingOptions _options;
    stasis::platform::RecordingHandlers _handlers;
    dispatch_queue_t _queue;
    // 在主线程用。已经调用过 finish 或 cancel 时，不再开始，也不再报告停止；cancel 以后不再调用任何回调。
    BOOL _isEnding;
    BOOL _isCanceled;
    SCStream *_stream;

    dispatch_source_t _timer;
    BOOL _isStopped;
    BOOL _isPaused;
    // 屏幕现在的画面。
    CVPixelBufferRef _screen;
    CVPixelBufferPoolRef _pool;
    stasis::platform::RecordingClock _clock;
    // 最后一帧在录屏里的时间。
    qint64 _last;

    // 写 MP4 时才有。
    AVAssetWriter *_writer;
    AVAssetWriterInput *_videoInput;
    AVAssetWriterInputPixelBufferAdaptor *_adaptor;
    AVAssetWriterInput *_audioInput;

    SoundSource _systemAudio;
    SoundSource _microphone;
    stasis::platform::SoundMixer _mixer;
    // 不写 MP4 时，把声音编码成 Opus。
    AVAudioConverter *_opus;
    qint64 _packetCount;
}

- (instancetype)initWithOptions:(const stasis::platform::RecordingOptions &)options
                       handlers:(stasis::platform::RecordingHandlers)handlers
{
    self = [super init];
    _options = options;
    _handlers = std::move(handlers);
    _queue = dispatch_queue_create(
        "com.stasis.recording",
        dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INITIATED, 0));
    NSDictionary *attributes = @{
        (id)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA),
        (id)kCVPixelBufferWidthKey : @(options.size.width()),
        (id)kCVPixelBufferHeightKey : @(options.size.height()),
        (id)kCVPixelBufferIOSurfacePropertiesKey : @{},
    };
    CVPixelBufferPoolCreate(nullptr, nullptr, (__bridge CFDictionaryRef)attributes, &_pool);
    return self;
}

- (void)dealloc
{
    CVPixelBufferRelease(_screen);
    CVPixelBufferPoolRelease(_pool);
}

- (void)startWithFilter:(SCContentFilter *)filter source:(CGRect)source
{
    if (_isEnding)
        return;
    if (NSError *error = _options.mp4Path.isEmpty() ? nil : [self createWriter]) {
        [self stopWithReason:QString::fromNSString(error.localizedDescription)];
        return;
    }

    SCStreamConfiguration *config = [[SCStreamConfiguration alloc] init];
    config.sourceRect = source;
    config.width = size_t(_options.size.width());
    config.height = size_t(_options.size.height());
    config.captureResolution = SCCaptureResolutionBest;
    config.pixelFormat = kCVPixelFormatType_32BGRA;
    config.colorSpaceName = kCGColorSpaceSRGB;
    config.showsCursor = YES;
    // 比送出画面的间隔密，每次都能拿到刚刚的画面。
    config.minimumFrameInterval = CMTimeMake(1, 60);
    config.capturesAudio = _options.systemAudio;
    config.sampleRate = kSampleRate;
    config.channelCount = 2;
    config.captureMicrophone = _options.microphone;

    _stream = [[SCStream alloc] initWithFilter:filter configuration:config delegate:self];
    NSError *error = nil;
    [_stream addStreamOutput:self type:SCStreamOutputTypeScreen sampleHandlerQueue:_queue error:&error];
    if (!error && _options.systemAudio)
        [_stream addStreamOutput:self type:SCStreamOutputTypeAudio sampleHandlerQueue:_queue error:&error];
    if (!error && _options.microphone)
        [_stream addStreamOutput:self type:SCStreamOutputTypeMicrophone sampleHandlerQueue:_queue error:&error];
    if (error) {
        [self stream:_stream didStopWithError:error];
        return;
    }
    [_stream startCaptureWithCompletionHandler:^(NSError *startError) {
        if (startError)
            [self stream:self->_stream didStopWithError:startError];
    }];

    _timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, _queue);
    dispatch_source_set_timer(_timer, DISPATCH_TIME_NOW, NSEC_PER_SEC / uint64_t(_options.framesPerSecond),
                              NSEC_PER_MSEC);
    __weak StasisRecorder *weakSelf = self;
    dispatch_source_set_event_handler(_timer, ^{ [weakSelf sendFrame]; });
    dispatch_resume(_timer);
}

// 返回失败的原因。
- (NSError *)createWriter
{
    NSError *error = nil;
    _writer = [AVAssetWriter assetWriterWithURL:[NSURL fileURLWithPath:_options.mp4Path.toNSString()]
                                       fileType:AVFileTypeMPEG4
                                          error:&error];
    if (!_writer)
        return error;
    // 不用下载完就能开始播放。
    _writer.shouldOptimizeForNetworkUse = YES;

    _videoInput =
        [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo
                                           outputSettings:@{
                                               AVVideoCodecKey : AVVideoCodecTypeH264,
                                               AVVideoWidthKey : @(_options.size.width()),
                                               AVVideoHeightKey : @(_options.size.height()),
                                               // 和截到的画面一致，系统就不会再转换颜色。
                                               AVVideoColorPropertiesKey : @{
                                                   AVVideoColorPrimariesKey : AVVideoColorPrimaries_ITU_R_709_2,
                                                   AVVideoTransferFunctionKey : AVVideoTransferFunction_IEC_sRGB,
                                                   AVVideoYCbCrMatrixKey : AVVideoYCbCrMatrix_ITU_R_709_2,
                                               },
                                               AVVideoCompressionPropertiesKey : @{
                                                   (id)kVTCompressionPropertyKey_Quality : @(kVideoQuality),
                                                   AVVideoProfileLevelKey : AVVideoProfileLevelH264HighAutoLevel,
                                                   AVVideoH264EntropyModeKey : AVVideoH264EntropyModeCABAC,
                                                   AVVideoMaxKeyFrameIntervalDurationKey : @(kKeyFrameSeconds),
                                                   AVVideoExpectedSourceFrameRateKey : @(_options.framesPerSecond),
                                                   AVVideoAllowFrameReorderingKey : @NO,
                                               },
                                           }];
    _videoInput.expectsMediaDataInRealTime = YES;
    _adaptor = [AVAssetWriterInputPixelBufferAdaptor assetWriterInputPixelBufferAdaptorWithAssetWriterInput:_videoInput
                                                                                sourcePixelBufferAttributes:nil];
    [_writer addInput:_videoInput];
    if (_options.systemAudio || _options.microphone) {
        _audioInput = [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeAudio
                                                         outputSettings:@{
                                                             AVFormatIDKey : @(kAudioFormatMPEG4AAC),
                                                             AVSampleRateKey : @(kSampleRate),
                                                             AVNumberOfChannelsKey : @2,
                                                             AVEncoderBitRateKey : @(kAacBitRate),
                                                         }];
        _audioInput.expectsMediaDataInRealTime = YES;
        [_writer addInput:_audioInput];
    }
    return [_writer startWriting] ? nil : _writer.error;
}

- (void)stream:(SCStream *)stream didOutputSampleBuffer:(CMSampleBufferRef)sample ofType:(SCStreamOutputType)type
{
    if (type != SCStreamOutputTypeScreen) {
        [self addSound:sample isMicrophone:type == SCStreamOutputTypeMicrophone];
        return;
    }
    // 画面没有变化时系统也会通知，这时没有图片。
    if (CVPixelBufferRef pixels = CMSampleBufferGetImageBuffer(sample)) {
        CVPixelBufferRelease(_screen);
        _screen = CVPixelBufferRetain(pixels);
    }
}

- (void)stream:(SCStream *)stream didStopWithError:(NSError *)error
{
    const QString reason = QString::fromNSString(error.localizedDescription);
    dispatch_async(dispatch_get_main_queue(), ^{ [self stopWithReason:reason]; });
}

- (void)stopWithReason:(QString)reason
{
    if (!std::exchange(_isEnding, YES))
        _handlers.onStopped(reason);
}

- (void)setPaused:(BOOL)paused
{
    dispatch_async(_queue, ^{ self->_isPaused = paused; });
}

// 把现在的画面复制一份，让 onFrame 在上面画，再写进文件。
- (void)sendFrame
{
    if (_isStopped || !_screen)
        return;
    // 在该送出画面的时刻暂停和继续，前后两帧的间隔才和平时一样。
    if (_isPaused) {
        if (_clock.isRunning())
            _clock.pause(now());
        return;
    }
    if (_clock.isStarted())
        [self writeSoundUntil:_clock.at(now() - qint64(kSoundDelay * kNanoseconds))];
    if (_writer && !_videoInput.readyForMoreMediaData)
        return;
    CVPixelBufferRef frame = nullptr;
    if (CVPixelBufferPoolCreatePixelBuffer(nullptr, _pool, &frame) != kCVReturnSuccess)
        return;
    const qint64 systemTime = now();
    if (!_clock.isStarted())
        [_writer startSessionAtSourceTime:kCMTimeZero];
    if (!_clock.isRunning())
        _clock.start(systemTime);
    _last = _clock.at(systemTime);

    CVPixelBufferLockBaseAddress(_screen, kCVPixelBufferLock_ReadOnly);
    CVPixelBufferLockBaseAddress(frame, 0);
    QImage image(static_cast<uchar *>(CVPixelBufferGetBaseAddress(frame)), _options.size.width(),
                 _options.size.height(), qsizetype(CVPixelBufferGetBytesPerRow(frame)), QImage::Format_RGB32);
    const auto *source = static_cast<const uchar *>(CVPixelBufferGetBaseAddress(_screen));
    const size_t sourceStride = CVPixelBufferGetBytesPerRow(_screen);
    for (int y = 0; y < image.height(); ++y)
        std::memcpy(image.scanLine(y), source + size_t(y) * sourceStride, size_t(image.width()) * 4);
    _handlers.onFrame(image, std::llround(double(_last) / NSEC_PER_MSEC));
    CVPixelBufferUnlockBaseAddress(frame, 0);
    CVPixelBufferUnlockBaseAddress(_screen, kCVPixelBufferLock_ReadOnly);

    CVBufferSetAttachment(frame, kCVImageBufferColorPrimariesKey, kCVImageBufferColorPrimaries_ITU_R_709_2,
                          kCVAttachmentMode_ShouldPropagate);
    CVBufferSetAttachment(frame, kCVImageBufferTransferFunctionKey, kCVImageBufferTransferFunction_sRGB,
                          kCVAttachmentMode_ShouldPropagate);
    CVBufferSetAttachment(frame, kCVImageBufferYCbCrMatrixKey, kCVImageBufferYCbCrMatrix_ITU_R_709_2,
                          kCVAttachmentMode_ShouldPropagate);
    if (_writer && ![_adaptor appendPixelBuffer:frame withPresentationTime:CMTimeMake(_last, kNanoseconds)]) {
        // 比如磁盘满了。
        _isStopped = YES;
        [self stream:_stream didStopWithError:_writer.error];
    }
    CVPixelBufferRelease(frame);
}

- (void)addSound:(CMSampleBufferRef)sample isMicrophone:(BOOL)isMicrophone
{
    const qint64 time = toNanoseconds(CMSampleBufferGetPresentationTimeStamp(sample));
    if (_isStopped || !_clock.isStarted() || _clock.isPausedAt(time))
        return;
    SoundSource &source = isMicrophone ? _microphone : _systemAudio;
    AVAudioPCMBuffer *sound = [self convertSound:sample from:source isMicrophone:isMicrophone];
    _mixer.add(source.mixed, toSamples(_clock.at(time)), sound.frameLength, sound.floatChannelData[0],
               sound.floatChannelData[1], 1);
}

- (AVAudioPCMBuffer *)convertSound:(CMSampleBufferRef)sample from:(SoundSource &)source isMicrophone:(BOOL)isMicrophone
{
    const AudioStreamBasicDescription *format =
        CMAudioFormatDescriptionGetStreamBasicDescription(CMSampleBufferGetFormatDescription(sample));
    // 录制时用户可能换了麦克风。
    if (!source.converter
        || std::memcmp(source.converter.inputFormat.streamDescription, format, sizeof(*format)) != 0) {
        AVAudioChannelLayout *layout = [AVAudioChannelLayout
            layoutWithLayoutTag:kAudioChannelLayoutTag_DiscreteInOrder | format->mChannelsPerFrame];
        source.converter = [[AVAudioConverter alloc]
            initFromFormat:[[AVAudioFormat alloc] initWithStreamDescription:format channelLayout:layout]
                  toFormat:mixFormat()];
        // 声卡可能有很多个声道，麦克风接在第一个，左右都放它。
        source.converter.channelMap = @[ @0, isMicrophone ? @0 : @1 ];
    }
    const auto frames = AVAudioFrameCount(CMSampleBufferGetNumSamples(sample));
    AVAudioPCMBuffer *input = [[AVAudioPCMBuffer alloc] initWithPCMFormat:source.converter.inputFormat
                                                            frameCapacity:frames];
    input.frameLength = frames;
    CMSampleBufferCopyPCMDataIntoAudioBufferList(sample, 0, int32_t(frames), input.mutableAudioBufferList);
    // 换算采样率以后，比按比例算的多不了几个。
    const auto capacity = AVAudioFrameCount(frames * kSampleRate / format->mSampleRate) + 64;
    AVAudioPCMBuffer *output = [[AVAudioPCMBuffer alloc] initWithPCMFormat:mixFormat() frameCapacity:capacity];
    // 输出没有装满，所以返回的状态总是“数据不够”。
    convert(source.converter, input, output);
    return output;
}

// 把 time 以前混合好的声音写进文件，没有声音的地方是静音。time 是录屏里的时间。
- (void)writeSoundUntil:(qint64)time
{
    const bool hasSound = _options.systemAudio || _options.microphone;
    if (!hasSound || (_writer && !_audioInput.readyForMoreMediaData))
        return;
    const CMTime start = CMTimeMake(_mixer.start(), kSampleRate);
    const qint64 frames = toSamples(time) - _mixer.start();
    if (frames <= 0)
        return;
    const std::vector<float> samples = _mixer.take(frames);
    AVAudioPCMBuffer *sound = [[AVAudioPCMBuffer alloc] initWithPCMFormat:mixFormat()
                                                            frameCapacity:AVAudioFrameCount(frames)];
    sound.frameLength = AVAudioFrameCount(frames);
    for (size_t i = 0; i < samples.size(); ++i)
        sound.floatChannelData[i % 2][i / 2] = samples[i];

    if (!_writer) {
        [self encodeSound:sound];
        return;
    }
    const CMSampleTimingInfo timing{CMTimeMake(1, kSampleRate), start, kCMTimeInvalid};
    CMSampleBufferRef sample = nullptr;
    CMSampleBufferCreate(nullptr, nullptr, false, nullptr, nullptr, sound.format.formatDescription, frames, 1, &timing,
                         0, nullptr, &sample);
    CMSampleBufferSetDataBufferFromAudioBufferList(sample, nullptr, nullptr, 0, sound.audioBufferList);
    [_audioInput appendSampleBuffer:sample];
    CFRelease(sample);
}

- (void)encodeSound:(AVAudioPCMBuffer *)sound
{
    if (!_opus) {
        const AudioStreamBasicDescription opus{
            .mSampleRate = kSampleRate,
            .mFormatID = kAudioFormatOpus,
            .mFramesPerPacket = kOpusPacketFrames,
            .mChannelsPerFrame = 2,
        };
        _opus = [[AVAudioConverter alloc] initFromFormat:mixFormat()
                                                toFormat:[[AVAudioFormat alloc] initWithStreamDescription:&opus]];
        _opus.bitRate = kOpusBitRate;
    }
    // 凑不满一个数据包的留到下一次。
    while (true) {
        AVAudioCompressedBuffer *packet =
            convert(_opus, sound,
                    [[AVAudioCompressedBuffer alloc] initWithFormat:_opus.outputFormat
                                                     packetCapacity:1
                                                  maximumPacketSize:_opus.maximumOutputPacketSize]);
        if (!packet)
            return;
        const auto size = qsizetype(packet.packetDescriptions[0].mDataByteSize);
        _handlers.onSound(QByteArray(static_cast<const char *>(packet.data), size),
                          _packetCount * kOpusPacketFrames * 1000 / kSampleRate);
        ++_packetCount;
    }
}

- (void)finish:(std::function<void(const QString &)>)done
{
    _isEnding = YES;
    [_stream stopCaptureWithCompletionHandler:nil];
    dispatch_async(_queue, ^{
        self->_isStopped = YES;
        const auto report = ^(const QString &error) {
            const QString text = error;
            dispatch_async(dispatch_get_main_queue(), ^{
                if (!self->_isCanceled)
                    done(text);
            });
        };
        if (!self->_clock.isStarted()) {
            report(tr("没有录到画面，请再录一次。"));
            return;
        }
        const qint64 end = self->_last + kNanoseconds / self->_options.framesPerSecond;
        [self writeSoundUntil:end];
        // 不写 MP4，或者写到一半失败了。
        if (self->_writer.status != AVAssetWriterStatusWriting) {
            report(QString::fromNSString(self->_writer.error.localizedDescription));
            return;
        }
        [self->_writer endSessionAtSourceTime:CMTimeMake(end, kNanoseconds)];
        [self->_writer finishWritingWithCompletionHandler:^{
            report(QString::fromNSString(self->_writer.error.localizedDescription));
        }];
    });
}

- (void)cancel
{
    _isEnding = YES;
    _isCanceled = YES;
    [_stream stopCaptureWithCompletionHandler:nil];
    // 正在处理的画面用到外面的对象，等它结束。
    dispatch_sync(_queue, ^{
        self->_isStopped = YES;
        if (self->_timer)
            dispatch_source_cancel(self->_timer);
        if (self->_writer.status == AVAssetWriterStatusWriting)
            [self->_writer cancelWriting];
    });
}

@end

namespace stasis::platform {

namespace {

class DisplayRecording : public ScreenRecording {
public:
    explicit DisplayRecording(StasisRecorder *recorder)
        : m_recorder(recorder)
    {
    }

    ~DisplayRecording() override { [m_recorder cancel]; }

    void setPaused(bool paused) override { [m_recorder setPaused:paused]; }

    void finish(std::function<void(const QString &)> done) override { [m_recorder finish:std::move(done)]; }

private:
    StasisRecorder *m_recorder;
};

} // namespace

std::unique_ptr<ScreenRecording> startScreenRecording(const RecordingOptions &options, RecordingHandlers handlers)
{
    QScreen *screen = QGuiApplication::screenAt(options.area.center().toPoint());
    const CGDirectDisplayID displayId = displayIdOf(nativeScreen(screen));
    const CGRect source = options.area.translated(-screen->geometry().topLeft()).toCGRect();

    StasisRecorder *recorder = [[StasisRecorder alloc] initWithOptions:options handlers:std::move(handlers)];
    __weak StasisRecorder *weakRecorder = recorder;
    [SCShareableContent
        getShareableContentExcludingDesktopWindows:YES
                               onScreenWindowsOnly:YES
                                 completionHandler:^(SCShareableContent *content, NSError *error) {
                                     dispatch_async(dispatch_get_main_queue(), ^{
                                         SCContentFilter *filter =
                                             content ? displayFilter(content, displayId, pinnedWindows(content)) : nil;
                                         if (filter)
                                             [weakRecorder startWithFilter:filter source:source];
                                         else
                                             [weakRecorder stopWithReason:error
                                                               ? QString::fromNSString(error.localizedDescription)
                                                               : tr("这块屏幕找不到了")];
                                     });
                                 }];
    return std::make_unique<DisplayRecording>(recorder);
}

bool hasMicrophoneAccess()
{
    return [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio] == AVAuthorizationStatusAuthorized;
}

void requestMicrophoneAccess(std::function<void(bool)> done)
{
    [AVCaptureDevice
        requestAccessForMediaType:AVMediaTypeAudio
                completionHandler:^(BOOL granted) { dispatch_async(dispatch_get_main_queue(), ^{ done(granted); }); }];
}

void openMicrophoneSettings()
{
    QDesktopServices::openUrl(
        QUrl(QStringLiteral("x-apple.systempreferences:com.apple.preference.security?Privacy_Microphone")));
}

} // namespace stasis::platform
