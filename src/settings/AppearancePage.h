#pragma once

#include <QWidget>

namespace stasis::settings {

// 设置里的“外观”：选浅色、深色，或者跟随系统。
class AppearancePage : public QWidget {
    Q_OBJECT

public:
    AppearancePage();
};

} // namespace stasis::settings
