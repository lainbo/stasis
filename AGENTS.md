# Stasis 开发指南（给 AI 编程助手）

Stasis 是常驻菜单栏的截图工具，用 C++20 和 Qt 6 Widgets 编写，系统相关的部分用 Objective-C++。目前只有 macOS 版本（Apple 芯片，macOS 14.4 以上），以后要做 Windows 版。

已完成：区域截图、复制、保存 PNG、箭头（F1）、直线（F2），回去编辑（F6：选中、移动、拖端点、改样式、删除）。其余功能见需求文档，都还没做。

## 先看哪份文档

| 想知道什么 | 看哪里 |
|---|---|
| 每个文件的职责、一次截图的流程、实现上的特殊处理、加功能时改哪里 | [docs/architecture.md](docs/architecture.md) |
| 功能编号 F1–F15、技术选型、每个复杂功能的难点和参考项目 | [需求与技术方案.md](需求与技术方案.md) |
| 用户操作、构建、签名、录屏权限、排查问题 | [README.md](README.md) |

改 `src/capture`、`src/annotation`、`src/ui` 之前，先读 `docs/architecture.md` 的“实现要点”，里面的特殊处理都有原因。

## 构建和运行

首次准备：

```bash
brew bundle
./scripts/create-local-signing-identity.sh
cmake --preset debug
```

日常构建：

```bash
cmake --build --preset debug
```

- 产物：`build/debug/Stasis.app`。发布构建把 `debug` 换成 `release`，产物在 `build/release/Stasis.app`。
- 运行：`open build/debug/Stasis.app`。需要看日志时直接运行 `build/debug/Stasis.app/Contents/MacOS/Stasis`。
- Stasis 没有程序坞图标，启动后只出现在菜单栏。旧的实例还在运行时，`open` 不会启动新构建的程序，要先从菜单栏退出旧的。
- 编译开了 `-Wall -Wextra`，提交前保持没有警告。
- `CMakeLists.txt` 逐个列出源文件和图标。新增 `.cpp`、`.h`、`.mm` 要加进去，图标还要加进 `qt_add_resources`。漏加的图标在运行时显示为空白，编译不会报错。
- 只需要 Xcode Command Line Tools，不需要完整的 Xcode。

## 代码结构

依赖方向：`app → capture → annotation / output / ui`。除 `annotation` 外各层都可以调用 `platform`，`annotation` 只依赖 Qt。

| 要改什么 | 从哪里开始 |
|---|---|
| 工具的名称、图标、样式选项、默认值 | `src/capture/Tools.cpp` 的 `toolSpecs()` |
| 标注画出来的形状、怎样算点中 | `src/annotation/LineAnnotation.cpp` |
| 标注的选中、拖动、删除，骨架的样子 | `src/annotation/AnnotationLayer.cpp` |
| 标注的公共数据（颜色、粗细范围） | `src/annotation/Style.h` |
| 当前工具、每种工具的样式、样式的保存和读取 | `src/capture/ToolState` |
| 二级菜单里的控件 | `src/capture/PropertyBar` |
| 工具栏有哪些按钮、怎么分组，截图界面的快捷键 | `src/capture/CaptureSession.cpp` 的构造函数 |
| 鼠标、滚轮、绘制、面板摆放、导出图片 | `src/capture/CaptureOverlay.cpp`，按下鼠标操作什么由 `targetAt()` 决定 |
| 选区的移动和缩放 | `src/capture/RegionSelector` |
| 主色、常用色、HEX 和 RGB 解析、色彩换算 | `src/ui/Colors` |
| 面板外观、面板里的按钮和分隔线 | `src/ui/Panel` |
| 全局快捷键、菜单栏菜单、权限引导 | `src/app/Application.cpp` |
| 截屏、窗口层级、全局快捷键的系统实现 | `src/platform/macos/*.mm` |

## 已有的公共代码，直接复用

- 颜色：主色用 `ui::kPrimaryColor`，常用色用 `ui::kPresetColors`，解析用户输入用 `ui::parseColor()`。不要在别处重写 `#d84a2e` 这类颜色值。
- 选颜色的控件：`ui::ColorControl`，已经包含常用色和选色面板。
- 粗细：范围用 `annotation::kMinWidth` 和 `kMaxWidth`，修改用 `ToolState::setWidth()`，它负责限制范围、保存和通知。滑块和滚轮都走这个函数。
- 改选中标注的样式：只改 `ToolState`（`setStyle()` 等），`CaptureOverlay` 会把它用到选中的标注上。
- 面板：外观用 `ui::applyPanelStyle()`，按钮用 `ui::createPanelButton()`，分隔线用 `ui::createPanelSeparator()`。
- 两点决定的标注（矩形、椭圆等）：继承 `annotation::TwoPointAnnotation`。
- 警告框：`ui/Alerts` 的 `showWarning()`。

## 代码约定

- 代码注释、界面文字、文档、提交说明都用简体中文。界面文字包在 `tr()` 里。
- 注释解释原因和使用限制，描述当前实现，不写修改经过。
- 命名空间：`app` 和 `capture` 用 `stasis`，其他目录用 `stasis::annotation`、`stasis::output`、`stasis::platform`、`stasis::ui`。
- 成员变量用 `m_` 前缀，常量用 `k` 前缀，头文件用 `#pragma once`，项目内的头文件从 `src` 开始写路径，例如 `"ui/Colors.h"`。文件内部的函数和常量放进匿名命名空间。
- 格式见 `.clang-format`（4 空格缩进，每行最多 120 列）。换行符用 LF。
- 系统 API 只能出现在 `src/platform/<系统>/`，`src/platform/*.h` 只用 Qt 类型声明接口。
- 用户设置存在 `QSettings`，标注样式的键是 `annotation/<工具>/color`、`width`、`variant`。`ToolSpec::settingsKey` 和 `Variant` 枚举的顺序都会影响已保存的设置，新样式加在枚举末尾，并和 `toolSpecs()` 里 `variants` 的顺序保持一致。

## 容易出错的地方

- **坐标**：选区和标注用覆盖窗口的逻辑像素，截图图片是物理像素，换算用 `CaptureOverlay::toPixels()`。
- **颜色**：程序里的颜色值是 sRGB，截图和窗口用显示器的色彩空间（多数 Mac 是 Display P3）。画之前用 `ui::fromSRgb()` 得到的转换处理，漏掉这一步颜色会偏艳。检查导出图片的颜色时，先把图片换算回 sRGB 再和 HEX 比较。
- **弹出窗口**：覆盖窗口的层级是 `NSScreenSaverWindowLevel`。菜单和弹出面板每次显示之前都要调用 `platform::preparePopupWindow()`，让层级高一级，否则会被覆盖窗口盖住。
- **透明弹出面板**：带 `WA_TranslucentBackground` 的顶层窗口不画样式表背景，背景要画在里面的子控件上，参考 `ColorPicker`。
- **键盘焦点**：截图界面的快捷键（Esc、回车、delete、⌘C、⌘S）挂在覆盖窗口上。面板里的按钮和滑块设为 `Qt::NoFocus`。以后在画面上直接输入文字时，要处理回车、Esc 和 delete 与这些快捷键的冲突。
- **多显示器**：每块屏幕一个 `CaptureOverlay`，各有自己的工具栏、二级菜单和标注，`ToolState` 只有一份。同一时间只有一块屏幕上有选区。
- **滚轮**：触摸板和鼠标滚轮的单位不同，还有惯性滚动和“自然滚动”方向，处理方式见 `CaptureOverlay::wheelEvent()`。
- **信号顺序**：`PropertyBar` 要先于 `CaptureOverlay` 连接 `toolChanged`，这样摆放面板时尺寸已经更新。

## 做后续功能时要先知道的接口现状

- **形状（F3）**：可以按现有结构直接加，步骤见 `docs/architecture.md` 的“以后加功能时改哪里”。
- **马赛克（F4）**：`Annotation::paint()` 只拿到画笔和颜色转换，拿不到原始截图像素，要先扩展接口。
- **撤销和重做**：还没有。标注的修改都经过 `AnnotationLayer`，从那里加。
- **二次编辑（F12）**：`Annotation` 还没有序列化。标注已经是保存完整数据的对象，在此基础上加。
- **高亮（F8）**：显示和导出时都是先画截图再画标注，正片叠底可以直接用 `QPainter::CompositionMode_Multiply`。
- **Shift 约束（F9）**：`Annotation::dragTo()` 和 `moveHandle()` 只收到位置，没有修饰键，需要传进去。
- **吸色（F10）**：读出的像素是显示器色彩空间的值，要换算成 sRGB，方向和 `ui::fromSRgb()` 相反。

需求文档 2.5 节列了还没定的问题（序号重排、录屏格式、长截图方向等）。做到相关功能时先问用户。

参考项目里 Flameshot、ksnip、macshot、ShareX、eSearch、Snow Shot 是 GPL，只能参考思路，不能复制代码。Stasis 用 MIT 许可证。各项目的许可证见需求文档第 5 节。

## 怎么验证改动

仓库里没有测试代码，也不加单元测试。界面改动用临时的端到端程序验证，程序放在仓库外，不提交。

截图界面依赖录屏权限和全局快捷键，自动化工具通常操作不了。可行的办法是写一个小程序，用自己生成的图片构造 `platform::ScreenFrame`，创建真实的 `CaptureSession` 并调用 `start()`，再发送 Qt 事件模拟操作：

```cmake
cmake_minimum_required(VERSION 3.25)
set(CMAKE_OSX_ARCHITECTURES arm64)
set(CMAKE_OSX_DEPLOYMENT_TARGET 14.4)
project(StasisE2E LANGUAGES CXX OBJCXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_OBJCXX_STANDARD 20)
find_package(Qt6 REQUIRED COMPONENTS Widgets Test)
qt_standard_project_setup()
# 配置时传入 -DSTASIS_DIR=<仓库路径> -DCMAKE_PREFIX_PATH=/opt/homebrew
file(GLOB SOURCES ${STASIS_DIR}/src/annotation/* ${STASIS_DIR}/src/capture/*
     ${STASIS_DIR}/src/output/* ${STASIS_DIR}/src/ui/*)
file(GLOB ICONS ${STASIS_DIR}/resources/icons/*.svg)
qt_add_executable(StasisE2E main.mm ${SOURCES} ${STASIS_DIR}/src/platform/macos/Windowing_mac.mm)
qt_add_resources(StasisE2E resources PREFIX / BASE ${STASIS_DIR}/resources FILES ${ICONS})
target_include_directories(StasisE2E PRIVATE ${STASIS_DIR}/src)
target_compile_options(StasisE2E PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
target_link_libraries(StasisE2E PRIVATE Qt6::Widgets Qt6::Test "-framework AppKit")
```

写这个程序时注意：

- 截图窗口会盖住用户的整个屏幕。一开始就用 `QTimer` 设 15 秒左右的强制退出（`std::_Exit`），运行前告诉用户屏幕会被短暂占用。
- 设置不同的 `organizationName` 和 `applicationName`，避免改掉用户的真实设置。
- 测试图片要设置 `devicePixelRatio` 和 `QColorSpace::DisplayP3`，这样才能查出坐标换算和颜色换算的错误。
- `CaptureOverlay` 是顶层窗口，从 `QApplication::topLevelWidgets()` 里找，工具栏等控件用 `findChild()` 找。
- 模拟点击菜单项不会关闭 `QMenu`，用 `setActiveAction()` 加回车键选择。
- 检查窗口前后顺序用 `CGWindowListCopyWindowInfo`，`NSApp.orderedWindows` 不包含弹出面板。
- 用 `QWidget::grab()` 保存界面图片查看效果，用 `CaptureOverlay::selectedImage()` 检查导出图片的像素。

这种方式不经过真实截屏、权限和全局快捷键。改了 `src/platform` 或 `src/app` 时，要运行 `Stasis.app` 实际操作一次，自己操作不了就请用户试，并说明哪些没有验证。

## 完成改动时

- 结构、流程或限制有变化时更新 `docs/architecture.md`，用户操作有变化时更新 `README.md`，完成了新功能或改了接口时更新本文件。
- 用户要求时才提交。提交说明的标题写结果，正文用列表写主要改动，参考已有提交。
