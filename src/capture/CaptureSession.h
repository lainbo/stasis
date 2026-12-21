#pragma once

#include "platform/ScreenCapture.h"

#include <QList>
#include <QObject>

#include <memory>
#include <vector>

class QAction;

namespace stasis {

class CaptureOverlay;
class ToolState;

// 一次截图：每块显示器一个覆盖窗口，同一时间只有一块屏幕上有选区。
// 选区确定后可以画标注，然后复制或保存，结束截图。
class CaptureSession : public QObject {
    Q_OBJECT

public:
    explicit CaptureSession(const QList<platform::ScreenFrame> &frames, QObject *parent = nullptr);
    ~CaptureSession() override;

    void start();

signals:
    // 截图界面已经关闭，可以销毁这个对象。
    void finished();

private:
    QAction *createAction(const QString &iconPath, const QString &text, const QList<QKeySequence> &shortcuts);
    CaptureOverlay *selectedOverlay() const;
    void updateActions();
    void copySelection();
    void saveSelection();
    void finish();

    ToolState *m_tools = nullptr;
    QAction *m_cancelAction = nullptr;
    QAction *m_saveAction = nullptr;
    QAction *m_copyAction = nullptr;
    QAction *m_deleteAction = nullptr;
    std::vector<std::unique_ptr<CaptureOverlay>> m_overlays;
};

} // namespace stasis
