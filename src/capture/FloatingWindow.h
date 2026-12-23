#pragma once

#include <Qt>

#include <memory>

class QString;
class QWidget;

namespace stasis {

// 截图窗口收起、露出真实的画面时，浮在屏幕最上层的窗口。

// 让 window 没有标题栏，背景透明。
void makeFloating(QWidget *window, Qt::WindowFlags flags = {});

// 装面板的窗口。半透明的顶层窗口不画样式表背景，所以面板是里面的子控件，窗口只露出圆角外的透明部分。
std::unique_ptr<QWidget> createPanelWindow(const QString &name, Qt::WindowFlags flags = {});

void showFloating(QWidget *window);

} // namespace stasis
