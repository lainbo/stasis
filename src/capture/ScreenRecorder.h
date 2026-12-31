#pragma once

#include "capture/RegionSelector.h"
#include "platform/KeyPresses.h"
#include "platform/OutsideClicks.h"
#include "platform/ScreenRecording.h"
#include "recording/FrameEffects.h"
#include "recording/FrameWriter.h"
#include "recording/RecordingFormat.h"

#include <QList>
#include <QObject>
#include <QPoint>
#include <QRect>
#include <QString>

#include <atomic>
#include <memory>
#include <optional>
#include <vector>

class QAction;
class QActionGroup;
class QLabel;
class QWidget;

namespace stasis {

class AreaFrame;
class CaptureToolbar;

enum class RecordingState { Stopped, Recording, Paused };

// 录屏的过程。截图窗口收起，露出真实的画面，屏幕上只有一圈边框标出录制的范围，和它旁边的工具栏。
// 先调整范围，选录什么、录成什么格式，再开始录，录完自动保存或者复制。录好的画面里没有这些窗口。
class ScreenRecorder : public QObject {
    Q_OBJECT

public:
    // screen 是显示器在全局坐标系里的位置，selection 从显示器的左上角算起，scale 是屏幕的缩放比例。
    // 调整范围时保持宽高比 ratio，为空时不限制。
    // recordAction 勾选表示在录屏的界面里，取消勾选回到截图。leaveAction 退出截图。
    ScreenRecorder(const QRect &screen, const QRectF &selection, qreal scale, const QSize &ratio, QAction *recordAction,
                   QAction *leaveAction);
    ~ScreenRecorder() override;

    // 显示边框和工具栏，工具栏接收键盘输入。
    void show();
    void hide();
    // 已经开始录时停下来，像点“完成”那样保存，存好以后发出 finished()。返回有没有开始录，包括已经停下、还没有存好的。
    bool keepRecording();
    // 框选的范围，可能已经调整过。
    QRectF selection() const { return m_selector.rect(); }

signals:
    // 开始录制或继续，或者暂停、不再录了。
    void recordingChanged(RecordingState state);
    // 录屏已经复制、保存或放弃，窗口可能还在。restorePrevious 为 false 时马上会打开剪辑窗口，不把前台还给上一个程序。
    void finished(bool restorePrevious = true);

private:
    class Edge;
    struct FormatOption;

    QAction *createOption(const QString &name, const QString &icon, const QString &detail);
    // 列出录成什么格式、录不录声音和各种效果，沿用上次的选择。
    void createOptions();
    const FormatOption &format() const;
    recording::ClickEffect clickEffect() const;
    void setMicrophoneOn(bool on);
    void setKeysOn(bool on);
    // 没有权限时说明原因，返回用户要不要打开系统设置。
    bool askToOpenSettings(const QString &title, const QString &detail);

    void startRecording();
    void setPaused(bool paused);
    // 不再接收点击和按键。
    void stopWatching();
    // 磁盘快满时停下。写满了文件就不完整，前面录到的也没有了。
    void stopWhenDiskIsFull();
    // 不再录了，等文件写完。
    void stopRecording();
    // 文件写完了，保存或复制它。error 是失败的原因。
    void finishRecording(const QString &error);
    void discard();

    // 换一组按钮。status 不为空时显示在最前面。
    void setToolbar(const QList<QList<QAction *>> &items, const QString &status = {});
    void setStatus(const QString &status);
    // 录制的范围，从显示器的左上角算起。
    QRectF recordedArea() const;
    void placeWindows();
    // 大小是 size 的工具栏放在桌面上的哪里。
    QPoint barPosition(const QSize &size) const;
    // 录选区时显示能拖动的边，录全屏时收起。
    void showEdges();

    QRect m_screen;
    RegionSelector m_selector;
    qreal m_scale;

    QAction *m_fullScreenAction = nullptr;
    QActionGroup *m_formats = nullptr;
    QAction *m_systemAudioAction = nullptr;
    QAction *m_microphoneAction = nullptr;
    QActionGroup *m_clickEffects = nullptr;
    QAction *m_keysAction = nullptr;
    // 正在录制时的按钮，停下以后不能再点。
    QActionGroup *m_recordingActions = nullptr;
    // 暂停以后变成“继续”。
    QAction *m_pauseAction = nullptr;
    QAction *m_stopAction = nullptr;
    QAction *m_trimAction = nullptr;
    bool m_isPaused = false;
    // 录完以后复制，不保存。
    bool m_copies = false;
    // 存好以后打开剪辑窗口。
    bool m_trims = false;
    // Stasis 正在退出，只保存，不再打开别的窗口。
    bool m_isLeaving = false;

    std::unique_ptr<AreaFrame> m_frame;
    // 开始录制以后为空，范围不能再变。
    std::vector<std::unique_ptr<Edge>> m_edges;
    // 工具栏在一个透明窗口里。
    std::unique_ptr<QWidget> m_barWindow;
    CaptureToolbar *m_toolbar = nullptr;
    QLabel *m_status = nullptr;
    // 用户把工具栏拖到了哪里，从显示器的左上角算起，可能超出屏幕。没有拖动过时为空，跟着录制的范围摆放。
    std::optional<QPoint> m_barPosition;

    // 正在录或录好的文件，还没有开始录时为空。
    QString m_path;
    // 不是用户要停时，停下的原因。
    QString m_stopReason;
    // 最后一帧的时间，单位是毫秒。在后台线程里更新。
    std::atomic<qint64> m_time = 0;
    std::unique_ptr<recording::FrameEffects> m_effects;
    // 录 MP4 时为空，由系统编码。
    std::unique_ptr<recording::FrameWriter> m_writer;
    std::unique_ptr<platform::OutsideClickWatcher> m_clicks;
    std::unique_ptr<platform::KeyPressWatcher> m_keys;
    // 它的回调用到上面的成员，所以先销毁它。
    std::unique_ptr<platform::ScreenRecording> m_recording;
};

} // namespace stasis
