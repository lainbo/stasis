# Stasis 开发约定

常驻菜单栏的截图工具，用 C++20 和 Qt 6 Widgets 编写，系统相关部分在 macOS 上用 Objective-C++，在 Windows 上用 C++/WinRT。功能和用法见 [README.md](README.md)，这样实现的原因写在代码旁的注释里，画图标前先读 [Icon.h](src/ui/Icon.h)。

## 每次改动

```bash
cmake --workflow --preset debug
```

这条命令依次构建、检查代码约定（`scripts/lint.py`）、运行截图界面的端到端测试（`tests/e2e`），再检查有没有测试没运行到的界面代码（`tests/coverage.py`）。全部通过才算完成。

- 改行为之前，先在 `tests/e2e` 里对应功能的测试类写出期望的结果，确认它失败，再改代码。修缺陷先用它重现。
- 覆盖检查只知道代码运行过，不知道结果对不对。每个用例都要像用户那样操作，再检查用户看得到的结果。
- 新工具加进 `toolSpecs()` 后，画、选中、移动、删除、撤销、颜色和重绘范围会自动检查，只补这个工具特有的行为。
- 检查报错时改代码。规则本身要变，就改检查，并告诉用户。

## 新规则写在哪里

选第一个可行的：类型或编译错误，端到端测试，`scripts/lint.py`，代码旁的注释。加了检查要故意违反一次，确认它会报错。

都不可行、只能靠判断的才写进本文件，不新增其他文档。要加一段文字时，用同一个真实任务，有这段和没有这段各运行 3 次，结果明显更好才保留。

## 检查管不到的

- `src/app` 和 `src/platform`：截屏、权限、全局快捷键、窗口层级不在端到端测试里。改了要运行 `build/debug/Stasis.app` 实际操作；自己操作不了就请用户试，并说明哪些没有验证。旧的实例还在运行时，`open` 不会启动新程序，要先从菜单栏退出。
- Stasis 用 MIT 许可证。参考别的项目时，GPL 和 LGPL 的（macshot、Flameshot、ksnip、kImageAnnotator、Snow Shot、ShareX、eSearch）只能参考思路，不能复制代码；MIT 的（Capso、capcap、ScrollSnap、Sparkle）复制时保留版权声明。
- 注释、界面文字、文档和提交说明用简体中文。用户要求时才提交。
