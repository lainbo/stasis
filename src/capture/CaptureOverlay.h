#pragma once

#include "capture/RegionSelector.h"
#include "platform/ScreenCapture.h"

#include <QFont>
#include <QImage>
#include <QList>
#include <QWidget>

class QAction;

namespace stasis {

class CaptureToolbar;

// 盖在一块显示器上的截图窗口：显示定格的画面，处理这块屏幕上的选区。
class CaptureOverlay : public QWidget {
    Q_OBJECT

public:
    // actions 显示在选区旁的工具栏里，它们的快捷键在这个窗口里始终可用。
    CaptureOverlay(const platform::ScreenFrame &frame, const QList<QAction *> &actions);

    bool hasSelection() const { return m_selector.hasSelection(); }
    void clearSelection();

    // 选区内的原始像素，带有显示器的色彩空间，DPI 按屏幕缩放比例设置。
    QImage selectedImage() const;

signals:
    void selectionStarted();
    void selectionChanged();
    // 双击选区。
    void confirmRequested();
    // 没有选区时点右键。
    void cancelRequested();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    QRect toPixels(const QRect &rect) const;
    QRect sizeLabelRect(const QString &text) const;
    QString sizeLabelText() const;
    QRect decorationBounds() const;
    void paintSelection(QPainter &painter, const QRect &dirty);
    void onSelectionUpdated();

    QImage m_image;
    QImage m_dimmed;
    QFont m_labelFont;
    RegionSelector m_selector;
    CaptureToolbar *m_toolbar = nullptr;
    QRect m_decorationBounds;
};

} // namespace stasis
