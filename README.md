# Stasis

Stasis 是一个常驻菜单栏的截图工具，用 C++ 和 Qt 6 编写。目前只有 macOS 版本，只支持 Apple 芯片的 Mac。

当前版本（0.1.0）提供区域截图，截好的图片可以复制到剪贴板或保存为 PNG 文件。整体需求和后续功能见 [需求与技术方案.md](需求与技术方案.md)，代码结构见 [docs/architecture.md](docs/architecture.md)。

## 使用

按 `⌃⌥A`（Control + Option + A），或点菜单栏里的 Stasis 图标再选“截图”，屏幕画面会定格，然后：

| 操作 | 方法 |
|---|---|
| 框选区域 | 按住鼠标左键拖动 |
| 调整选区 | 拖动选区的边或角；在选区内拖动可以移动整个选区 |
| 复制到剪贴板 | 点工具栏的复制按钮，或按 `⌘C`、回车，或双击选区 |
| 保存为图片 | 点工具栏的保存按钮，或按 `⌘S` |
| 重新框选 | 在选区外按住左键重新拖动，或点右键清除当前选区 |
| 退出截图 | 按 `Esc`，或在没有选区时点右键 |

复制或保存后截图界面自动关闭，前台交还给截图前正在使用的程序，可以直接粘贴。保存对话框默认打开上次保存的文件夹（第一次是桌面），文件名形如 `截图 2026-12-21 09.30.15.png`。

## 构建

需要：

- Apple 芯片的 Mac，macOS 14.4 或更新版本
- Xcode Command Line Tools（`xcode-select --install`），不需要完整的 Xcode
- Homebrew

安装依赖（cmake、ninja、qtbase、qtsvg）：

```bash
brew bundle
```

创建本机开发用的签名证书，只需要做一次：

```bash
./scripts/create-local-signing-identity.sh
```

配置并构建：

```bash
cmake --preset debug
```

```bash
cmake --build --preset debug
```

运行：

```bash
open build/debug/Stasis.app
```

发布用的构建把 `debug` 换成 `release`，产物在 `build/release/Stasis.app`。

### 签名证书和录屏权限

macOS 按应用的代码签名记住“录屏与系统录音”权限。构建时 CMake 会在钥匙串里查找名为“Stasis Local Development”的证书：

- 找到就用它签名。签名身份固定，重新构建后权限仍然有效。
- 找不到就用临时签名（`-`）。临时签名每次构建都会变化，每次构建后都要重新授予权限。

`STASIS_CODESIGN_IDENTITY` 记录在 CMake 缓存里。先配置过构建目录、后创建证书时，要重新配置一次：

```bash
cmake --preset debug -DSTASIS_CODESIGN_IDENTITY="Stasis Local Development"
```

第一次截图时 Stasis 会提示需要权限，点“打开系统设置”，在“隐私与安全性 → 录屏与系统录音”里打开 Stasis 的开关，再按系统提示退出并重新打开 Stasis。

需要从头测试授权流程时，可以清除已授予的权限：

```bash
tccutil reset ScreenCapture com.stasis.Stasis
```

## 排查问题

- 崩溃报告在 `~/Library/Logs/DiagnosticReports/`，文件名以 `Stasis-` 开头。
- 从终端直接运行 `build/debug/Stasis.app/Contents/MacOS/Stasis` 可以看到 Qt 输出的警告和日志。
- 快捷键被其他程序占用时，Stasis 启动时会提示，这时仍然可以从菜单栏图标开始截图。

## 许可证

Stasis 以 [MIT 许可证](LICENSE) 发布。程序动态链接 Qt 6，Qt 按 LGPLv3 授权使用。
