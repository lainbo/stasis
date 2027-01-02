#pragma once

#include <QWidget>

namespace stasis::settings {

class Card;

// 设置里的“通用”：界面的语言和外观，开机时要不要自动启动。
class GeneralPage : public QWidget {
    Q_OBJECT

public:
    GeneralPage();

private:
    // 在 card 里加上语言和自动启动。
    void addStartup(Card *card);
    // 在 card 里加上主题和截图工具栏的样式。
    void addAppearance(Card *card);
};

} // namespace stasis::settings
