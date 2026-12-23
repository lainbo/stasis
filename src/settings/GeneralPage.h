#pragma once

#include <QWidget>

namespace stasis::settings {

// 设置里的“通用”：开机时要不要自动启动。
class GeneralPage : public QWidget {
    Q_OBJECT

public:
    GeneralPage();
};

} // namespace stasis::settings
