#pragma once

#include <QList>
#include <QWidget>

class QAction;

namespace stasis {

// 选区旁边的工具栏，每个 QAction 显示成一个按钮。以后的标注工具也作为 QAction 加进来。
class CaptureToolbar : public QWidget {
    Q_OBJECT

public:
    CaptureToolbar(const QList<QAction *> &actions, QWidget *parent);

    // 优先放在选区下方并与右边对齐；下方放不下就放到上方，上下都放不下就放进选区里。
    void placeNear(const QRect &selection);
};

} // namespace stasis
