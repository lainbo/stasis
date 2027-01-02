#pragma once

#include <QWidget>

#include <memory>

namespace stasis {
class CaptureToolbar;
}

namespace stasis::settings {

// 照现在的样式画出来的截图工具栏。只给人看，不能操作。
class ToolbarPreview : public QWidget {
public:
    explicit ToolbarPreview(QWidget *parent);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    // 工具栏的大小在创建时按样式定好，阴影也跟着它，所以换了样式就整个重建。
    void rebuild();
    void place();

    // 工具栏和它的阴影都在这里面。
    std::unique_ptr<QWidget> m_stage;
    CaptureToolbar *m_toolbar = nullptr;
};

} // namespace stasis::settings
