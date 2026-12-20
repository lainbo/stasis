# Stasis 代码结构

本文说明代码怎样分层、一次截图经过哪些模块、几个不明显的实现原因，以及以后加功能时改哪里。

## 目录与分层

```
src/
├── main.cpp                 创建 QApplication 和 Application
├── app/                     常驻部分：菜单栏图标、全局快捷键、权限提示，发起每一次截图
├── capture/                 截图界面：覆盖窗口、选区、工具栏，一次截图的生命周期
├── output/                  图片输出：复制到剪贴板、保存文件
├── ui/                      各模块共用的界面小部件（目前只有警告框）
└── platform/                系统相关功能的接口
    └── macos/               macOS 实现（Objective-C++）
```

依赖方向是 `app → capture → output / ui`，三层都可以调用 `platform`。`platform` 下的头文件只用 Qt 类型声明接口，各系统在自己的子目录里实现。`app`、`capture`、`output`、`ui` 里不出现系统 API，以后加 Windows 版时这几层不用改。

| 文件 | 职责 |
|---|---|
| `app/Application` | 注册快捷键，建立菜单栏图标；检查录屏权限，没有权限时显示引导；截屏完成后创建 `CaptureSession` |
| `capture/CaptureSession` | 一次截图。每块显示器一个覆盖窗口，持有“退出截图”“保存”“复制”三个 `QAction`，结束时发出 `finished` |
| `capture/CaptureOverlay` | 盖在一块显示器上的窗口。显示定格画面，把鼠标事件交给 `RegionSelector`，绘制选区、把手和尺寸标签，取出选区图片 |
| `capture/RegionSelector` | 选区的纯逻辑：新建、移动、拖边角调整大小，限制在屏幕范围内。不依赖任何控件 |
| `capture/CaptureToolbar` | 选区旁的工具栏，每个 `QAction` 显示成一个按钮 |
| `output/ImageOutput` | 复制图片到剪贴板；弹出保存对话框，写 PNG，记住上次的文件夹 |
| `ui/Alerts` | 中文按钮的警告框 |
| `platform/ScreenCapture` | 截屏权限的检查和申请；截取所有显示器 |
| `platform/GlobalHotkey` | 全局快捷键 |
| `platform/Windowing` | 覆盖窗口的层级和桌面空间设置；切换前台应用 |

## 一次截图的流程

1. 用户按下快捷键，`GlobalHotkey` 发出 `activated`，进入 `Application::startCapture()`。截图界面已经打开时直接返回。
2. 没有录屏权限时显示引导对话框，流程结束。
3. `platform::captureScreens()` 在后台截取每块显示器，截图时排除 Stasis 自己的窗口，完成后在主线程回调。
4. `Application` 用截图结果创建 `CaptureSession`。`start()` 设置并显示每个覆盖窗口，把 Stasis 切到前台，让鼠标所在屏幕的窗口接收键盘输入。
5. 用户在某块屏幕上开始拖新选区时，其他屏幕上的选区被清除，同一时间只有一个选区。
6. 复制：`output::copyImage()`。保存：先收起覆盖窗口，再调用 `output::saveImageWithDialog()`。
7. `finish()` 隐藏所有覆盖窗口，把前台交还给截图前的程序，发出 `finished`，`Application` 随后销毁这个 `CaptureSession`。

## 实现要点

**坐标和像素。** `RegionSelector` 和覆盖窗口里的坐标都是逻辑像素。截图图片是物理像素，并设置了 `devicePixelRatio`。`CaptureOverlay::toPixels()` 负责从逻辑像素换算到物理像素，选区尺寸标签显示的也是物理像素。导出的图片按缩放比例写入 DPI（2 倍屏是 144 DPI），和系统自带截图一致，在预览等应用里按屏幕上的大小显示。

**颜色。** Qt 绘制窗口时按显示器的色彩空间解释像素。截屏结果先转换到 `NSScreen.colorSpace`，再把这个色彩空间的 ICC 配置写进 `QImage`。这样定格画面和真实屏幕颜色一致，剪贴板里的 TIFF 和保存的 PNG 也带着同一份色彩配置。

**动作统一用 `QAction`。** 工具栏按钮和截图界面里的快捷键都来自 `CaptureSession` 创建的 `QAction`。动作加到每个覆盖窗口上，所以快捷键在整个窗口里有效；选区为空时“复制”“保存”被禁用，按钮和快捷键同时失效。

**覆盖窗口。** 窗口层级设为 `NSScreenSaverWindowLevel`，能盖住菜单栏和程序坞；同时允许出现在所有桌面空间和全屏应用之上。这些设置要在 `winId()` 创建原生窗口之后、显示之前做，Qt 之后不会再改层级。

**切换前台。** Stasis 是菜单栏程序（`LSUIElement`），平时不在前台。截图界面打开时用 `activateIgnoringOtherApps:YES` 切到前台，否则用户正在使用其他应用时系统会拒绝激活，截图界面收不到按键。结束时把前台交还给之前的应用。

**截屏回调的生命周期。** `ScreenCapture_mac.mm` 里的 Objective-C block 只复制按值捕获的 C++ 对象，所以传给 block 的 `jobs` 和 `done` 都按值传递，不能改成引用参数。

**签名和权限。** 录屏权限按代码签名识别应用。构建后的 `codesign` 步骤用固定的本地证书签名，重新构建不会让权限失效，详见 README。

## 以后加功能时改哪里

**Windows 版。** 在 `src/platform/windows/` 下实现 `GlobalHotkey.h`、`ScreenCapture.h`、`Windowing.h` 三个接口，需求文档已经选好了对应的系统 API（截屏用 Windows.Graphics.Capture，快捷键用 `RegisterHotKey`）。`CMakeLists.txt` 目前在非 Apple 平台直接报错，到时按平台选择 `platform` 下的源文件和链接库，macOS 专用的部分（部署版本、`OBJCXX`、签名步骤、Info.plist）放进 `if(APPLE)`。

**标注、马赛克、文字等编辑工具。** 每个工具对应一个 `QAction`，加进 `CaptureSession` 传给覆盖窗口的动作列表，工具栏会自动显示按钮。编辑内容画在 `CaptureOverlay` 上，`selectedImage()` 在返回前把标注合成进选区图片，复制和保存的代码不用改。选区确定后的编辑状态和选区调整的状态要区分开，避免拖动画笔时移动选区。

**新的输出方式。** 例如保存为 JPEG、钉在屏幕上，在 `output/` 里新增函数，再在 `CaptureSession` 里加一个 `QAction` 调用它。

**设置项。** 保存文件夹已经通过 `QSettings` 记住。以后的快捷键、默认保存格式等设置也放进 `QSettings`，设置界面放在 `app/` 或 `ui/`。

## 已知限制

- 选区只能在一块屏幕内，不能跨屏框选。
- 截图快捷键固定为 `⌃⌥A`，没有设置界面。快捷键按 ANSI 键盘上的按键位置注册，支持 A–Z、0–9 和 F1–F12。
- 只能保存为 PNG。
- 在保存对话框里点“取消”，这次截图直接结束，不回到选区。
