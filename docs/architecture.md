# Stasis 代码结构

本文说明代码怎样分层、一次截图经过哪些模块、几个不明显的实现原因，以及以后加功能时改哪里。

## 目录与分层

```
src/
├── main.cpp                 创建 QApplication 和 Application
├── app/                     常驻部分：菜单栏图标、全局快捷键、权限提示，发起每一次截图
├── capture/                 截图界面：覆盖窗口、选区、工具栏、标注工具，一次截图的生命周期
├── annotation/              标注对象：数据和绘制，不依赖界面控件
├── output/                  图片输出：复制到剪贴板、保存文件
├── ui/                      各模块共用的界面部件：颜色、面板外观、选颜色的控件、警告框
└── platform/                系统相关功能的接口
    └── macos/               macOS 实现（Objective-C++）
```

依赖方向是 `app → capture → annotation / output / ui`，`annotation` 只依赖 Qt。除 `annotation` 外各层都可以调用 `platform`。`platform` 下的头文件只用 Qt 类型声明接口，各系统在自己的子目录里实现。`app`、`capture`、`output`、`ui` 里不出现系统 API，以后加 Windows 版时这几层不用改。

| 文件 | 职责 |
|---|---|
| `app/Application` | 注册快捷键，建立菜单栏图标；检查录屏权限，没有权限时显示引导；截屏完成后创建 `CaptureSession` |
| `capture/CaptureSession` | 一次截图。每块显示器一个覆盖窗口，持有“退出截图”“保存”“复制”“删除标注”四个 `QAction` 和标注工具状态 `ToolState`，结束时发出 `finished` |
| `capture/CaptureOverlay` | 盖在一块显示器上的窗口。显示定格画面；按鼠标按下的位置，把操作交给 `RegionSelector`（调整选区）或 `AnnotationLayer`（画、选中、拖动标注）；滚轮调整粗细；摆放工具栏和二级菜单；取出合成了标注的选区图片 |
| `capture/RegionSelector` | 选区的纯逻辑：新建、移动、拖边角调整大小，限制在屏幕范围内。不依赖任何控件 |
| `capture/CaptureToolbar` | 选区旁的工具栏。每项一个按钮，多个工具合成一项时按钮带下拉菜单 |
| `capture/Tools` | 工具目录：每种工具的名称、图标、样式选项、默认样式，以及按工具创建标注对象、由标注对象得到工具 |
| `capture/ToolState` | 当前选中的工具和每种工具的样式（颜色、粗细、样式序号），所有覆盖窗口共用，保存在 `QSettings` 里；每种工具一个可勾选的 `QAction` |
| `capture/PropertyBar` | 二级菜单：按当前工具显示样式按钮、粗细滑块和颜色控件，改动写回 `ToolState` |
| `annotation/Style` | 标注样式：颜色、粗细、样式序号，以及粗细的范围 |
| `annotation/Annotation` | 标注对象的基类；`TwoPointAnnotation` 是由起点和终点决定的标注 |
| `annotation/LineAnnotation` | 直线（直线、波浪线）和箭头（等宽、渐细） |
| `annotation/AnnotationLayer` | 一块屏幕上的全部标注，以及画新标注、选中、拖动和删除的过程；画选中标注的骨架和端点。不依赖任何控件 |
| `output/ImageOutput` | 复制图片到剪贴板；弹出保存对话框，写 PNG，记住上次的文件夹 |
| `ui/Colors` | 主色和常用色，解析用户输入的 HEX、RGB，sRGB 到显示器色彩空间的换算 |
| `ui/Panel` | 工具栏、二级菜单、选色面板共用的外观，以及面板里的按钮和分隔线 |
| `ui/ColorControl` | 一排常用色加一个自定义颜色按钮，点自定义按钮打开 `ColorPicker` |
| `ui/ColorPicker` | 弹出式选色面板：饱和度、明度区域，色相条，HEX、RGB 输入框 |
| `ui/Alerts` | 中文按钮的警告框 |
| `platform/ScreenCapture` | 截屏权限的检查和申请；截取所有显示器 |
| `platform/GlobalHotkey` | 全局快捷键 |
| `platform/Windowing` | 覆盖窗口和弹出窗口的层级、覆盖窗口的桌面空间设置；切换前台应用 |

## 一次截图的流程

1. 用户按下快捷键，`GlobalHotkey` 发出 `activated`，进入 `Application::startCapture()`。截图界面已经打开时直接返回。
2. 没有录屏权限时显示引导对话框，流程结束。
3. `platform::captureScreens()` 在后台截取每块显示器，截图时排除 Stasis 自己的窗口，完成后在主线程回调。
4. `Application` 用截图结果创建 `CaptureSession`。`start()` 设置并显示每个覆盖窗口，把 Stasis 切到前台，让鼠标所在屏幕的窗口接收键盘输入。
5. 用户在某块屏幕上开始拖新选区时，其他屏幕上的选区被清除，同一时间只有一个选区。
6. 选区确定后，用户在工具栏里选标注工具，在选区上画标注。画好的标注可以选中后移动、拖端点或删除。标注保存在这块屏幕的 `AnnotationLayer` 里，只显示在选区内。选区被清除时标注一起清除，工具收起。
7. 复制：`output::copyImage()`。保存：先收起覆盖窗口，再调用 `output::saveImageWithDialog()`。
8. `finish()` 隐藏所有覆盖窗口，把前台交还给截图前的程序，发出 `finished`，`Application` 随后销毁这个 `CaptureSession`。

## 实现要点

**坐标和像素。** `RegionSelector` 和覆盖窗口里的坐标都是逻辑像素。截图图片是物理像素，并设置了 `devicePixelRatio`。`CaptureOverlay::toPixels()` 负责从逻辑像素换算到物理像素，选区尺寸标签显示的也是物理像素。导出的图片按缩放比例写入 DPI（2 倍屏是 144 DPI），和系统自带截图一致，在预览等应用里按屏幕上的大小显示。

**颜色。** Qt 绘制窗口时按显示器的色彩空间解释像素。截屏结果先转换到 `NSScreen.colorSpace`，再把这个色彩空间的 ICC 配置写进 `QImage`。这样定格画面和真实屏幕颜色一致，剪贴板里的 TIFF 和保存的 PNG 也带着同一份色彩配置。

**标注的颜色。** 程序里的颜色值都按 sRGB 理解，和用户输入的 HEX、设计稿一致。截图画面和界面按显示器的色彩空间显示（见上一条），所以画标注、色块和选色渐变之前，都用 `ui::fromSRgb()` 得到的转换换算到显示器的色彩空间。在 Display P3 屏幕上，`#d84a2e` 写进图片的原始值约为 `#c85439`，按图片自带的色彩配置显示出来仍是 `#d84a2e`。

**标注对象。** 每个标注保存起点、终点和样式，绘制时随时重画，覆盖窗口和导出图片用同一段绘制代码。标注坐标是覆盖窗口的逻辑像素，不随选区移动，落在选区外的部分也完整保留，只在绘制时裁掉，所以选区拖大后会重新显示；`selectedImage()` 把标注画进选区图片时平移到选区左上角。

**鼠标按下时操作什么。** `CaptureOverlay::targetAt()` 按固定的顺序判断，按下、指针形状和双击都用它：

1. 选中标注的端点。
2. 选区的边和角。选了标注工具时也能调整选区。
3. 标注本身。
4. 其余的地方：选了工具就画新标注，没选工具就移动选区或重新框选。

标注在选区外不显示，所以在选区外点不中；已选中的标注例外，它的骨架在选区外也显示，落在外面的端点仍然可以拖动。

**选中的标注。** 同一时间最多选中一个，由 `AnnotationLayer` 记录。画完的标注自动选中，点空白处、换工具、收起工具时取消选中。骨架只画在界面上，`selectedImage()` 不包含它。拖动按鼠标每次移动的距离计算，按下时没对准端点中心也不会跳动。

**选中的标注和工具保持一致。** 选了工具时，选中标注的类型、颜色、粗细和样式始终和 `ToolState` 里的当前工具相同，所以二级菜单和滚轮只改 `ToolState`，`CaptureOverlay` 收到样式变化后把整套样式用到选中的标注上。点选标注时反过来，先把工具换成它的类型和样式；打开工具时，如果选中的标注正好是这种类型，工具也换成它的样式。类型不同，或者收起了工具，就取消选中。工具的样式同时也是下一笔的样式，并保存到设置里。

**滚轮调整粗细。** 选了工具时，滚轮和触摸板改的是当前工具的粗细。鼠标滚轮每格改变 1；触摸板按滑动距离计算，每 10 像素改变 1，手指离开后的惯性滚动不计。打开“自然滚动”时系统会反转方向，这里按手指和滚轮的实际方向算：向上变粗。

**动作统一用 `QAction`。** 工具栏按钮和截图界面里的快捷键都来自 `CaptureSession` 创建的 `QAction`。动作加到每个覆盖窗口上，所以快捷键在整个窗口里有效；选区为空时“复制”“保存”“删除标注”被禁用，按钮和快捷键同时失效。

**覆盖窗口。** 窗口层级设为 `NSScreenSaverWindowLevel`，能盖住菜单栏和程序坞；同时允许出现在所有桌面空间和全屏应用之上。这些设置要在 `winId()` 创建原生窗口之后、显示之前做，Qt 之后不会再改层级。

**弹出窗口的层级。** 工具栏的下拉菜单和选色面板是独立的弹出窗口，层级要比覆盖窗口高一级，由 `platform::preparePopupWindow()` 设置。Qt 默认给它们和覆盖窗口相同的层级，而同层级的窗口被点击时，系统可能把它提到最前面：通过 UU 远程点击下拉箭头时，覆盖窗口会在松开鼠标后盖住刚打开的菜单，看起来像菜单自己收起了。Qt 每次弹出时可能重建原生窗口，所以每次显示之前都要设置一次：菜单在 `aboutToShow` 信号里设置，选色面板在 `popup()` 里设置。

**弹出面板的背景。** 带 `WA_TranslucentBackground` 的顶层窗口不画样式表背景，选色面板的圆角背景画在里面的子控件上，窗口本身只提供圆角外的透明区域。

**切换前台。** Stasis 是菜单栏程序（`LSUIElement`），平时不在前台。截图界面打开时用 `activateIgnoringOtherApps:YES` 切到前台，否则用户正在使用其他应用时系统会拒绝激活，截图界面收不到按键。结束时把前台交还给之前的应用。

**截屏回调的生命周期。** `ScreenCapture_mac.mm` 里的 Objective-C block 只复制按值捕获的 C++ 对象，所以传给 block 的 `jobs` 和 `done` 都按值传递，不能改成引用参数。

**签名和权限。** 录屏权限按代码签名识别应用。构建后的 `codesign` 步骤用固定的本地证书签名，重新构建不会让权限失效，详见 README。

## 以后加功能时改哪里

**Windows 版。** 在 `src/platform/windows/` 下实现 `GlobalHotkey.h`、`ScreenCapture.h`、`Windowing.h` 三个接口，需求文档已经选好了对应的系统 API（截屏用 Windows.Graphics.Capture，快捷键用 `RegisterHotKey`）。`CMakeLists.txt` 目前在非 Apple 平台直接报错，到时按平台选择 `platform` 下的源文件和链接库，macOS 专用的部分（部署版本、`OBJCXX`、签名步骤、Info.plist）放进 `if(APPLE)`。

**新的标注工具（形状、高亮、序号等）。**

1. 在 `annotation/` 里写一个 `Annotation` 子类，实现拖动、判断是否太小、端点、平移、命中判断、范围和绘制。选中、移动、拖端点和删除由 `AnnotationLayer` 统一处理。由两个点决定的（矩形、椭圆）继承 `TwoPointAnnotation`。颜色用 `toTarget.map()` 换算后再画。
2. 在 `capture/Tools` 的 `Tool` 里加一项，在 `toolSpecs()` 里写名称、图标、样式选项和默认样式，在 `createAnnotation()` 里创建对应的对象，在 `toolOf()` 里反过来由对象得到工具。`ToolState` 会自动为它建 `QAction`、读写设置。
3. 在 `CaptureSession` 的 `toolbarItems` 里放进 `m_tools->action(...)`。和别的工具放在同一项里就合成一个下拉按钮。
4. 二级菜单按工具说明显示样式按钮，粗细和颜色控件所有工具共用。需要新的属性（比如文字的字体、序号的起始值）时，在 `Style` 里加字段，在 `PropertyBar` 里加对应的控件。

复制和保存的代码不用改：`selectedImage()` 会把所有标注合成进选区图片。

**新的输出方式。** 例如保存为 JPEG、钉在屏幕上，在 `output/` 里新增函数，再在 `CaptureSession` 里加一个 `QAction` 调用它。

**设置项。** 保存文件夹已经通过 `QSettings` 记住。以后的快捷键、默认保存格式等设置也放进 `QSettings`，设置界面放在 `app/` 或 `ui/`。

## 已知限制

- 选区只能在一块屏幕内，不能跨屏框选。
- 没有撤销。
- 二级菜单只在选了标注工具时显示。没选工具时点选标注，可以移动、拖端点和删除，要改颜色、粗细和样式，得先打开对应的工具。
- 截图快捷键固定为 `⌃⌥A`，没有设置界面。快捷键按 ANSI 键盘上的按键位置注册，支持 A–Z、0–9 和 F1–F12。
- 只能保存为 PNG。
- 在保存对话框里点“取消”，这次截图直接结束，不回到选区。
