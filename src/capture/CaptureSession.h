#pragma once

#include "capture/CaptureHistory.h"
#include "platform/ScreenCapture.h"

#include <QList>
#include <QObject>

#include <memory>
#include <vector>

class QAction;

namespace stasis {

class Magnifier;
class ScreenRecorder;
class ScrollCapture;
class TargetPicker;
class ToolState;
enum class RecordingState;

// 一次截图：每块显示器一个覆盖窗口，同一时间只有一个选区。
// 选区确定后可以画标注，然后复制、保存或固定在屏幕上，结束截图。长截图在滚动截取和画标注之间来回切换。
// 录屏有自己的界面，录完就结束。
class CaptureSession : public QObject {
    Q_OBJECT

public:
    // windows 见 platform::ScreenCaptureResult。截图完成后记进 history，它要比这个对象活得久。
    CaptureSession(const QList<platform::ScreenFrame> &frames, const QList<platform::ScreenWindow> &windows,
                   CaptureHistory &history, QObject *parent = nullptr);
    ~CaptureSession() override;

    void start();
    // 正在录屏时停下来保存，存好以后发出 finished()。返回有没有在录，包括已经停下、还没有存好的。
    bool keepRecording();

signals:
    // 截图界面已经关闭，可以销毁这个对象。
    void finished();
    // 开始录屏、暂停、继续，或者不再录了。
    void recordingChanged(RecordingState state);

private:
    CaptureOverlay *selectedOverlay() const;
    void updateActions();
    // 后退一步：有选区时放弃它，回到识别窗口的阶段，否则退出截图。pos 是鼠标在屏幕上的位置。
    // 选区里有标注或长图时不放弃，正在滚动的只停下来。
    void goBack(const QPoint &pos);
    void closeTool();
    // 显示的是现在的画面，不是以前的截图。
    bool isCurrent() const { return m_shown == m_moments.size() - 1; }
    // 把截图界面现在的样子存进 m_moments，并返回它。
    const CaptureMoment &keepMoment();
    // 截图界面换成 m_moments 里的第 index 个，超出范围时什么也不做。
    void showMoment(qsizetype index);
    // 恢复上一次截图的选区，只在还没有选区时调用。
    void restoreSelection();
    // 显示或去掉截图那一刻的鼠标指针。不算标注的一步，不能撤销。
    void togglePointer();
    // 开始或停止长截图的滚动截取。停止后在截图窗口里显示拼好的长图。
    void setScrolling(bool scrolling);
    // 收起截图窗口，准备录屏，或者还没有录就回到截图。
    void setRecording(bool recording);
    // 把拼好的长图交给截图窗口。
    void takeLongImage();
    void copySelection();
    // 识别选区里的文字，写入剪贴板。截图界面马上关闭，识别完才结束这次截图。
    void copyText();
    void saveSelection();
    void pinSelection();
    void showOverlays();
    void hideWindows();
    void finish();

    ToolState *m_tools = nullptr;
    TargetPicker *m_picker = nullptr;
    QAction *m_copyAction = nullptr;
    QAction *m_pinAction = nullptr;
    // 有选区时才能用的动作。
    QList<QAction *> m_selectionActions;
    QAction *m_restoreAction = nullptr;
    QAction *m_pointerAction = nullptr;
    // 勾选表示正在滚动截取。
    QAction *m_scrollAction = nullptr;
    // 滚动截取时工具栏里的按钮，比截图窗口多了滚动方向。
    QList<QList<QAction *>> m_scrollToolbarItems;
    QAction *m_horizontalAction = nullptr;
    // 勾选表示在录屏的界面里。
    QAction *m_recordAction = nullptr;
    QAction *m_leaveAction = nullptr;
    // 开始过长截图以后才有。
    std::unique_ptr<ScrollCapture> m_scroll;
    // 在录屏的界面里才有。
    std::unique_ptr<ScreenRecorder> m_recorder;
    CaptureHistory &m_history;
    // 可以来回切换的截图，从旧到新，最后一个是现在的画面。正在显示的那个，离开时才更新。
    QList<CaptureMoment> m_moments;
    qsizetype m_shown = 0;
    // 上一次截图的选区，没有时为空，以及它在 m_overlays 里的哪一个上。
    QRect m_lastSelection;
    qsizetype m_lastScreen = 0;
    std::vector<std::unique_ptr<CaptureOverlay>> m_overlays;
    // 用户关掉放大镜时为空。它是截图窗口的子控件，要先于截图窗口销毁。
    std::unique_ptr<Magnifier> m_magnifier;
};

} // namespace stasis
