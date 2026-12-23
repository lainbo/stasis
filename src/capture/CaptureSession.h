#pragma once

#include "platform/ScreenCapture.h"

#include <QList>
#include <QObject>

#include <memory>
#include <vector>

class QAction;

namespace stasis {

class CaptureOverlay;
class Magnifier;
class ScrollCapture;
class TargetPicker;
class ToolState;

// 一次截图：每块显示器一个覆盖窗口，同一时间只有一块屏幕上有选区。
// 选区确定后可以画标注，然后复制、保存或固定在屏幕上，结束截图。长截图在滚动截取和画标注之间来回切换。
class CaptureSession : public QObject {
    Q_OBJECT

public:
    // windows 见 platform::ScreenCaptureResult。
    CaptureSession(const QList<platform::ScreenFrame> &frames, const QList<platform::ScreenWindow> &windows,
                   QObject *parent = nullptr);
    ~CaptureSession() override;

    void start();

signals:
    // 截图界面已经关闭，可以销毁这个对象。
    void finished();

private:
    QAction *createAction(const QString &iconPath, const QString &text, const QList<QKeySequence> &shortcuts);
    CaptureOverlay *selectedOverlay() const;
    void updateActions();
    // 后退一步：有选区时放弃它，回到识别窗口的阶段，否则退出截图。pos 是鼠标在屏幕上的位置。
    // 选区里有标注或长图时不放弃，正在滚动的只停下来。
    void goBack(const QPoint &pos);
    void closeTool();
    // 开始或停止长截图的滚动截取。停止后在截图窗口里显示拼好的长图。
    void setScrolling(bool scrolling);
    // 把拼好的长图交给截图窗口。
    void takeLongImage();
    void copySelection();
    // 识别选区里的文字，写入剪贴板。截图界面马上关闭，识别完才结束这次截图。
    void copyText();
    void saveSelection();
    void pinSelection();
    void hideWindows();
    void finish();

    ToolState *m_tools = nullptr;
    TargetPicker *m_picker = nullptr;
    QAction *m_cancelAction = nullptr;
    QAction *m_saveAction = nullptr;
    QAction *m_copyAction = nullptr;
    QAction *m_pinAction = nullptr;
    // 勾选表示正在滚动截取。
    QAction *m_scrollAction = nullptr;
    // 滚动截取时工具栏里的按钮，比截图窗口多了滚动方向。
    QList<QList<QAction *>> m_scrollToolbarItems;
    QAction *m_horizontalAction = nullptr;
    // 开始过长截图以后才有。
    std::unique_ptr<ScrollCapture> m_scroll;
    std::vector<std::unique_ptr<CaptureOverlay>> m_overlays;
    // 用户关掉放大镜时为空。它是截图窗口的子控件，要先于截图窗口销毁。
    std::unique_ptr<Magnifier> m_magnifier;
};

} // namespace stasis
