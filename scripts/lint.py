#!/usr/bin/env python3
"""检查编译器和端到端测试管不到的项目约定。由 ctest 运行，也可以直接执行。"""

import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# 每个目录可以引用哪些目录的头文件，引用自己目录的不用写。
LAYERS = {
    "annotation": set(),
    "platform": set(),
    "ui": {"platform"},
    "output": {"ui", "platform"},
    "ocr": set(),
    "recording": {"platform", "ui"},
    "capture": {"annotation", "ocr", "output", "recording", "ui", "platform"},
    "update": {"platform"},
    "settings": {"capture", "output", "ui", "update", "platform"},
    "app": {"capture", "settings", "annotation", "output", "ui", "update", "platform"},
}
# app 和 capture 直接用 stasis，其他目录用自己的名字。
PLAIN_NAMESPACE = {"app", "capture"}
# 只能在这些目录里使用的第三方库，每个系统上都有。
LIBRARIES = {
    "ocr": {"onnxruntime_cxx_api.h", "ReadBarcode.h"},
    "platform": {"EbSvtAv1Enc.h"},
    "recording": {"EbSvtAv1Enc.h", "mkvmuxer/mkvmuxer.h"},
}

# 允许存在的文档和字节数上限。AGENTS.md 每次会话都会整份读进上下文，上限贴近现有大小，要加内容就得先删。
DOCS = {"AGENTS.md": 2300, "README.md": None}
DOC_SUFFIXES = {".md", ".mdc", ".mdx", ".txt", ".rst", ".adoc"}

# 测试随着功能一直增加，放在一个文件里会越来越难读，改一行也要全部重新编译。
MAX_TEST_LINES = 1000

# 面板里的图标按这几个颜色替换成深色外观的颜色，写成别的值不会跟着变。
ICON_COLORS = {"none", "#3a3a3c", "#fff"}
# 菜单栏图标里的 black 换成在菜单栏或任务栏上看得清的颜色，红点和蓝点不变。
MENU_BAR_ICONS = {"tray.svg", "tray-recording.svg", "tray-paused.svg"}
MENU_BAR_COLORS = {"none", "black", "#ff3b30", "#0a84ff"}
# QtSvg 对滤镜、遮罩和样式表的支持不完整，<text> 会跟着电脑上的字体变。
ICON_ELEMENTS = {"path", "rect", "circle", "ellipse"}

HAN = re.compile(r"[\u4e00-\u9fff]")
# 依次匹配注释、原始字符串、普通字符串，三者互不混淆。
TOKEN = re.compile(r'(?P<comment>//[^\n]*|/\*.*?\*/)|R"\((?P<raw>.*?)\)"|"(?P<text>(?:\\.|[^"\\\n])*)"', re.S)
TRANSLATED = re.compile(r'(?:\btr\(|\btranslate\(\s*"[^"]*",)\s*(?:"(?:\\.|[^"\\\n])*"\s*)*$')

errors = []


def report(path, text, offset, message):
    line = text.count("\n", 0, offset) + 1
    errors.append(f"{path}:{line}: {message}")


def project_files():
    output = subprocess.check_output(
        ["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"], cwd=ROOT, text=True
    )
    return [Path(name) for name in output.split("\0") if name and (ROOT / name).exists()]


def check_format(sources):
    result = subprocess.run(
        ["xcrun", "clang-format", "--dry-run", "-Werror", *map(str, sources)], cwd=ROOT, capture_output=True, text=True
    )
    if result.returncode:
        found = sorted(set(re.findall(r"^(\S+?:\d+):\d+: error", result.stderr, re.M)))
        errors.extend(f"{place}: 格式不符合 .clang-format，运行 xcrun clang-format -i <文件>" for place in found)
        if not found:
            errors.append(result.stderr.strip())


def check_includes(path, text, layer):
    # 只有 src/platform/<系统>/ 下的文件可以使用系统 API。
    system_code = layer == "platform" and len(path.parts) == 4
    for match in re.finditer(r'^#\s*(?:include|import)\s*([<"])([^>"]+)[>"]', text, re.M):
        style, name = match.groups()
        if style == "<":
            if not system_code and not re.fullmatch(r"Q\w+|[a-z_]+", name) and name not in LIBRARIES.get(layer, ()):
                report(path, text, match.start(), f"<{name}> 是系统头文件，只能在 src/platform/<系统>/ 里使用")
            continue
        if not (ROOT / "src" / name).exists():
            report(path, text, match.start(), f'"{name}" 要写成从 src 开始的路径')
            continue
        target = name.split("/")[0]
        if layer and target != layer and target not in LAYERS[layer]:
            report(path, text, match.start(), f"{layer} 不能依赖 {target}，允许的依赖见 scripts/lint.py 的 LAYERS")


def check_source(path, preset_colors):
    text = (ROOT / path).read_text()
    layer = path.parts[1] if len(path.parts) > 2 else None
    if layer and layer not in LAYERS:
        errors.append(f"{path}: 新目录 src/{layer} 要先在 scripts/lint.py 的 LAYERS 里写明依赖")
        return

    check_includes(path, text, layer)
    if path.suffix == ".h" and not text.startswith("#pragma once\n"):
        report(path, text, 0, "头文件要以 #pragma once 开头")
    if layer:
        namespace = "stasis" if layer in PLAIN_NAMESPACE else f"stasis::{layer}"
        if not re.search(rf"^namespace {namespace} \{{$", text, re.M):
            report(path, text, 0, f"这个目录的代码要放在 namespace {namespace} 里")

    for match in TOKEN.finditer(text):
        literal = match["text"]
        if literal is None:
            continue
        if HAN.search(literal) and not TRANSLATED.search(text, 0, match.start()):
            report(path, text, match.start(), "界面文字要包在 tr() 里")
        icon = literal.removeprefix(":/")
        if icon != literal and not (ROOT / "resources" / icon).exists():
            report(path, text, match.start(), f"找不到图标 resources/{icon}，界面上会显示为空白")
        # 设置窗口给图标整体着色，白色会和旁边的颜色染成一样。
        elif icon != literal and (layer == "settings" or text[: match.start()].endswith(".icon = QStringLiteral(")):
            if "#fff" in (ROOT / "resources" / icon).read_text():
                report(path, text, match.start(), f"设置窗口也用 resources/{icon}，里面不能有 #fff，会糊成一块")

    code = TOKEN.sub(lambda match: " " * len(match[0]) if match["comment"] else match[0], text)
    if path != Path("src/ui/Colors.h"):
        for match in re.finditer(r'(?:\b0x|"#)([0-9a-fA-F]{6})\b', code):
            if match[1].lower() in preset_colors:
                report(path, text, match.start(), "主色和常用色引用 ui/Colors.h 里的常量")
    if layer in {"capture", "ui"} and path != Path("src/ui/Icon.cpp"):
        for match in re.finditer(r"\bQIcon\((?!\))", code):
            report(path, text, match.start(), "面板里的图标用 ui::createIcon()，深色外观下才看得清")
    # 弹出窗口默认和截图窗口同一层级，可能被截图窗口盖住。
    if layer in {"capture", "ui"} and "preparePopupWindow(" not in code:
        for match in re.finditer(r"\bnew (?:QMenu|QComboBox)\b|\bQt::Popup\b", code):
            report(path, text, match.start(), "弹出窗口每次显示之前要调用 platform::preparePopupWindow()")


def check_test(path):
    lines = (ROOT / path).read_text().count("\n")
    if lines > MAX_TEST_LINES:
        errors.append(f"{path}: {lines} 行，超过上限 {MAX_TEST_LINES}。按功能分出新的测试类，放进 tests/e2e，不要提高上限")


def check_icon(path, primary_color):
    root = ET.parse(ROOT / path).getroot()
    if [root.get(name) for name in ("width", "height", "viewBox")] != ["24", "24", "0 0 24 24"]:
        errors.append(f'{path}: 画布要写成 width="24" height="24" viewBox="0 0 24 24"')
    for element in root.iter():
        name = element.tag.split("}")[-1]
        if element is not root and name not in ICON_ELEMENTS:
            errors.append(f"{path}: 不能用 <{name}>，只用 {'、'.join(sorted(ICON_ELEMENTS))}")
        if path.name in MENU_BAR_ICONS:
            for key in ("fill", "stroke"):
                if element.get(key, "none") not in MENU_BAR_COLORS:
                    errors.append(f"{path}: {key} 不能用 {element.get(key)}，菜单栏图标只用 {'、'.join(sorted(MENU_BAR_COLORS))}")
            continue
        for key in ("fill", "stroke"):
            color = element.get(key, "none")
            if color not in ICON_COLORS | {primary_color}:
                errors.append(f"{path}: {key} 不能用 {color}，前景写小写的 #3a3a3c，反白写 #fff，强调用主色 {primary_color}")
        for key in ("opacity", "fill-opacity", "stroke-opacity"):
            if 0.45 <= float(element.get(key, 1)) <= 0.55:
                errors.append(f"{path}: {key} 要避开 0.45 到 0.55，正好在明暗中间，深色外观的测试分不清它算亮还是算暗")


def check_docs(files):
    for path in files:
        if path.name == "CMakeLists.txt" or path.suffix.lower() not in DOC_SUFFIXES and path.name != ".cursorrules":
            continue
        # 许可证放进安装包，给用户看。
        if path.parts[:2] == ("resources", "licenses"):
            continue
        name = str(path)
        if name not in DOCS:
            errors.append(f"{name}: 不新增文档。规则写成检查，原因写在代码注释里")
            continue
        text = (ROOT / path).read_text()
        size = len(text.encode())
        if DOCS[name] and size > DOCS[name]:
            errors.append(f"{name}: {size} 字节，超过上限 {DOCS[name]}。把能检查的内容改成检查，再删掉文字，不要提高上限")
        for match in re.finditer(r"\]\((?!https?:)([^)#]+)[^)]*\)", text):
            if not (ROOT / match[1]).exists():
                report(path, text, match.start(), f"链接的文件 {match[1]} 不存在")


def main():
    files = project_files()
    sources = [path for path in files if path.suffix in {".cpp", ".h", ".mm"}]
    colors = (ROOT / "src/ui/Colors.h").read_text()
    preset_colors = {value.lower() for value in re.findall(r"fromRgb\(0x([0-9a-fA-F]{6})\)", colors)}

    check_format(sources)
    for path in sources:
        if path.parts[0] == "src":
            check_source(path, preset_colors)
        elif path.parts[0] == "tests":
            check_test(path)
    primary_color = "#" + re.search(r"kPrimaryColor = QColor::fromRgb\(0x([0-9a-f]{6})\)", colors)[1]
    for path in files:
        if path.parts[:2] == ("resources", "icons"):
            check_icon(path, primary_color)
    check_docs(files)

    print("\n".join(errors) or "没有发现问题")
    return bool(errors)


if __name__ == "__main__":
    sys.exit(main())
