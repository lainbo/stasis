#!/usr/bin/env python3
"""检查编译器和端到端测试管不到的项目约定。由 ctest 运行，也可以直接执行。"""

import json
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# 每个目录可以引用哪些目录的头文件，引用自己目录的不用写。
LAYERS = {
    "annotation": set(),
    "platform": set(),
    "config": {"platform"},
    "ui": {"config", "platform"},
    "output": {"config", "ui", "platform"},
    "ocr": set(),
    "recording": {"platform", "ui"},
    "collage": {"config", "output", "ui", "platform"},
    "trim": {"config", "output", "ui", "platform"},
    "capture": {"annotation", "collage", "config", "ocr", "output", "recording", "trim", "ui", "platform"},
    "update": {"config", "platform"},
    "settings": {"capture", "config", "output", "ui", "update", "platform"},
    "app": {"capture", "collage", "settings", "trim", "annotation", "output", "ui", "update", "platform"},
}
# app 和 capture 直接用 stasis，其他目录用自己的名字。
PLAIN_NAMESPACE = {"app", "capture"}
# 只能在这些目录里使用的第三方库，每个系统上都有。
LIBRARIES = {
    "ocr": {"onnxruntime_cxx_api.h", "ReadBarcode.h"},
    "output": {"avif/avif.h", "webp/encode.h", "webp/mux.h"},
    "recording": {"EbSvtAv1Enc.h", "mkvmuxer/mkvmuxer.h"},
    "update": {"mldsa_native.h"},
}

# 允许存在的文档和字节数上限（None 表示不限）。AGENTS.md 每次会话都会整份读进上下文，上限贴近现有大小，要加内容就得先删；RELEASING.md 只给维护者发版时看。
DOCS = {"AGENTS.md": 2300, "RELEASING.md": None}
# 英文的 README.md，和其他语言的 README.<语言标签>.md。
README = re.compile(r"README(\.[\w-]+)?\.md")
# README 里的代码块、标题的层级和配图的文件名。代码块在最前面，里面的 # 才不会当成标题。
README_PART = re.compile(r"^```.*?^```|^(#+) |!\[[^\]]*\]\((?:[^)]*/)?([^)/]+)\)", re.M | re.S)
# README 里用 “ ” 引起来的要和界面上的文字一样。这些是系统和其他程序里的名称、画布上的按钮和举的例子。
OTHER_NAMES = {
    "README.md": {
        "Applications", "System Settings", "Privacy & Security", "Open Anyway", "More info", "Run anyway", "Settings",
        "Apps", "Installed apps", "Pictures", "Login Items & Extensions", "Movies", "Videos", "Accessibility",
        "Screen & System Audio Recording", "System & App Protection Override",
        "Override System Protections", "Device Control and Data Access", "Input Monitoring", "Stasis Local Development",
        "Desktop development with C++", "x64 Native Tools Command Prompt for VS 2022", "1:1", "1", "一", "+",
    },
    "README.zh-Hans.md": {
        "应用程序", "系统设置", "隐私与安全性", "仍要打开", "更多信息", "仍要运行", "设置", "应用", "已安装的应用", "图片",
        "登录项与扩展", "影片", "视频", "辅助功能", "录屏与系统录音", "系统与App保护覆盖",
        "覆盖系统保护", "输入监控", "Stasis Local Development", "使用 C++ 的桌面开发",
        "x64 Native Tools Command Prompt for VS 2022", "1:1", "1", "一", "+",
    },
}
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
# 直接写在代码里的英文界面文字：首字母大写的词，或者空格隔开的几个词。
ENGLISH_TEXT = re.compile(r"[A-Z][a-z]+[….!?:]*|[A-Za-z][a-z]*(?:,? [\w’]+)+[….!?:]*")
# 每种语言都一样的名称，和键盘上印的字。
SAME_IN_EVERY_LANGUAGE = {"Stasis", "Mac", "Windows", "Consolas", "Del", "Fwd Del", "Backspace", "Delete"}
# 不显示文字的目录，里面的字符串交给系统或写进文件。
SILENT_LAYERS = {"platform", "ocr", "recording"}
# 依次匹配注释、原始字符串、普通字符串，三者互不混淆。
TOKEN = re.compile(r'(?P<comment>//[^\n]*|/\*.*?\*/)|R"\((?P<raw>.*?)\)"|"(?P<text>(?:\\.|[^"\\\n])*)"', re.S)
# 查界面文字，或者先把键存起来，用到时再查。
TEXT_LOOKUP = re.compile(r'\b(?:(?:tr|QT_TR_NOOP)\(|translate\(\s*"[^"]*",)\s*$')

# 界面文字以英文为准，中文和英文一起写。其他语言可以只翻译一部分，没翻译的显示英文。
ENGLISH = Path("translations/en.json")
CHINESE = Path("translations/zh-Hans.json")
# 用户看不懂的说法，和现在统一用的说法。
REPLACED_WORDS = {"以前的截图": "历史截图", "固定在屏幕": "贴到屏幕上"}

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


def read_texts(path):
    """按 (键, 文字) 列出一种语言的全部文字，重复的键也在里面。"""
    source = (ROOT / path).read_text()
    try:
        return json.loads(source, object_pairs_hook=list)
    except json.JSONDecodeError as error:
        report(
            path,
            source,
            error.pos,
            '这一行或上一行的格式不对。每行写成 "键": "文字"，行尾加逗号，最后一行不加，文字里的引号用 “ ”。'
            ' / Something is wrong with this line or the one above. Write each line as "key": "text", with a comma'
            " after every line except the last, and use “ ” for quotes inside the text.",
        )


def check_translations(languages, literals):
    """翻译的人可能不懂中文，报错写中英两种文字。literals 是代码里所有的字符串。"""
    english = dict(languages[ENGLISH])
    for path, pairs in languages.items():
        source = (ROOT / path).read_text()
        texts = dict(pairs)

        def report_key(key, message):
            report(path, source, source.rfind(f'"{key}"'), f'"{key}" {message}')

        for key, count in Counter(key for key, _ in pairs).items():
            if count > 1:
                report_key(key, "写了不止一次，只留一条。 / appears more than once. Keep only one.")
        for key, text in texts.items():
            if key not in english:
                report_key(
                    key,
                    "在 en.json 里没有，删掉这一行，或者改成 en.json 里的键。"
                    " / is not in en.json. Delete this line, or change it to a key from en.json.",
                )
            elif not isinstance(text, str) or not text:
                report_key(
                    key,
                    "没有写文字，界面上会是空白。还没翻译就删掉这一行，会显示英文。"
                    " / has no text and would show up blank. If it isn’t translated yet, delete this line to show English.",
                )
            elif set(re.findall(r"%\d", text)) != set(re.findall(r"%\d", str(english[key]))):
                report_key(
                    key,
                    f"里的 %1、%2 要和英文一样，程序会把它们换成数字、文件名等内容。英文是：{english[key]}"
                    " / must use the same %1 and %2 as the English text. Stasis replaces them with numbers, file names, and so on."
                    f" English: {english[key]}",
                )
        if license_section := texts.get("settings.about.openSource.file"):
            check_anchor(path, source, source.find(f'"{license_section}"'), license_section)
        for key in sorted((english.keys() if path == CHINESE else {"language.name"}) - texts.keys()):
            errors.append(f'{path}: 缺少 "{key}"，加上这一条。 / "{key}" is missing. Add it.')
    for key in sorted(english.keys() - literals):
        source = (ROOT / ENGLISH).read_text()
        report(
            ENGLISH,
            source,
            source.find(f'"{key}"'),
            f'程序没有用到 "{key}"，从每个语言文件里删掉。 / Stasis doesn’t use "{key}". Delete it from every language file.',
        )


def check_source(path, preset_colors, keys):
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
        if HAN.search(literal):
            report(path, text, match.start(), '界面文字写进 translations/ 里的 en.json 和 zh-Hans.json，代码里写 tr("键")')
        if TEXT_LOOKUP.search(text, 0, match.start()):
            if literal not in keys:
                report(path, text, match.start(), f'translations/en.json 里没有 "{literal}"，界面上会直接显示这个键')
        elif layer not in SILENT_LAYERS and ENGLISH_TEXT.fullmatch(literal) and literal not in SAME_IN_EVERY_LANGUAGE:
            report(path, text, match.start(), f'"{literal}" 换语言时不会变，写进 translations/，代码里写 tr("键")')
        icon = literal.removeprefix(":/")
        if icon != literal and not icon.startswith("translations") and not (ROOT / "resources" / icon).exists():
            report(path, text, match.start(), f"找不到图标 resources/{icon}，界面上会显示为空白")
        # 设置窗口给图标整体着色，白色会和旁边的颜色染成一样。
        elif icon.endswith(".svg") and (layer == "settings" or text[: match.start()].endswith(".icon = QStringLiteral(")):
            if "#fff" in (ROOT / "resources" / icon).read_text():
                report(path, text, match.start(), f"设置窗口也用 resources/{icon}，里面不能有 #fff，会糊成一块")

    code = TOKEN.sub(lambda match: " " * len(match[0]) if match["comment"] else match[0], text)
    if path != Path("src/ui/Colors.h"):
        for match in re.finditer(r'(?:\b0x|"#)([0-9a-fA-F]{6})\b', code):
            if match[1].lower() in preset_colors:
                report(path, text, match.start(), "主色和常用色引用 ui/Colors.h 里的常量")
    # Windows 上还用它读写别的程序和系统的注册表，那不是 Stasis 的设置。
    if path != Path("src/config/Setting.cpp") and layer != "platform":
        for match in re.finditer(r"\bQSettings\b", code):
            report(path, text, match.start(), "设置用 config::Setting 声明，备份里才会有它，下线以后旧的值才会自动失效")
    if layer in {"capture", "ui"} and path != Path("src/ui/Icon.cpp"):
        for match in re.finditer(r"\bQIcon\((?!\))", code):
            report(path, text, match.start(), "面板里的图标用 ui::createIcon()，深色外观下才看得清")
    # 弹出窗口默认和截图窗口同一层级，可能被截图窗口盖住。
    if layer in {"capture", "ui"} and "preparePopupWindow(" not in code:
        for match in re.finditer(r"\bnew QMenu\b|\bQt::Popup\b", code):
            report(path, text, match.start(), "弹出窗口每次显示之前要调用 platform::preparePopupWindow()")
    # 菜单、下拉列表和阴影各只有一种画法，新写的界面才和原有的一个样子。菜单栏图标的菜单在 macOS 上由系统显示。
    styled = any(
        "applyPanelMenuStyle(" in (ROOT / path.with_suffix(suffix)).read_text()
        for suffix in (".h", ".cpp")
        if (ROOT / path.with_suffix(suffix)).exists()
    )
    if layer != "app" and not styled:
        for match in re.finditer(r"\bnew QMenu\b|^ *QMenu \w+;", code, re.M):
            report(path, text, match.start(), "菜单用 ui::applyPanelMenuStyle() 画成面板，和别的菜单一个样子")
    for match in re.finditer(r"\bnew QComboBox\b", code):
        report(path, text, match.start(), "下拉框用 settings::ComboBox，展开的列表才和菜单一个样子")
    for match in re.finditer(r"\bQGraphicsDropShadowEffect\b", code):
        report(path, text, match.start(), "阴影用 ui/PanelShadow.h 里的 add…Shadow()，浓淡和范围才和别的面板一样")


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


def anchors(text):
    """GitHub 给每个标题生成的锚点。"""
    titles = re.findall(r"^#+ (.+)", re.sub(r"^```.*?^```", "", text, flags=re.M | re.S), re.M)
    return {re.sub(r"[^\w\- ]", "", title.lower()).replace(" ", "-") for title in titles}


def check_anchor(path, text, offset, target):
    """target 是“文件#锚点”，文件为空时是 path 自己。"""
    name, _, anchor = target.partition("#")
    file = ROOT / (name or path)
    if not file.exists():
        report(path, text, offset, f"链接的文件 {name} 不存在 / There is no file {name}")
    elif anchor and anchor not in anchors(file.read_text()):
        report(path, text, offset, f"{file.name} 里没有标题 #{anchor} / {file.name} has no heading #{anchor}")


def check_docs(files):
    for path in files:
        if path.name == "CMakeLists.txt" or path.suffix.lower() not in DOC_SUFFIXES and path.name != ".cursorrules":
            continue
        # 许可证放进安装包，给用户看。
        if path.parts[:2] == ("resources", "licenses"):
            continue
        name = str(path)
        if name not in DOCS and not README.fullmatch(name):
            errors.append(f"{name}: 不新增文档。规则写成检查，原因写在代码注释里")
            continue
        text = (ROOT / path).read_text()
        size = len(text.encode())
        if (limit := DOCS.get(name)) is not None and size > limit:
            errors.append(f"{name}: {size} 字节，超过上限 {limit}。把能检查的内容改成检查，再删掉文字，不要提高上限")
        for match in re.finditer(r"\]\((?!https?:)([^)]+)\)", text):
            check_anchor(path, text, match.start(), match[1])


def check_readmes(files, languages):
    """每种语言的 README 都和英文的有一样的标题层级、代码块和配图，顺序也一样，写的都是现在的版本和界面文字。"""
    def parts(text):
        found = [(match.start(), match[1] or match[2] or "```") for match in README_PART.finditer(text)]
        return [*found, (len(text), "结尾 / the end")]

    english = parts((ROOT / "README.md").read_text())
    readmes = [path for path in files if README.fullmatch(str(path))]
    version = re.search(r"^project\(Stasis VERSION (\S+)", (ROOT / "CMakeLists.txt").read_text(), re.M)[1]
    for path in readmes:
        text = (ROOT / path).read_text()
        language = path.stem.partition(".")[2] or "en"
        # 默认打开的是英文，从开头能换成别的语言。
        intro = text.split("\n## ")[0]
        for other in readmes:
            if other != path and f"]({other})" not in intro:
                report(path, text, 0, f"开头要有到 {other} 的链接 / Add a link to {other} at the top")
        if version not in intro:
            report(path, text, 0, f"开头写的版本要和 CMakeLists.txt 一样，是 {version} / The version at the top must be {version}")
        if language == "en":
            # 引号和代码里可以举中文的例子，开头的链接写各种语言自己的名称。
            prose = re.sub(r"`[^`\n]*`|“[^”]*”|\[[^\]]*\]\(README", lambda part: "-" * len(part[0]), text)
            if match := HAN.search(prose):
                report(path, text, match.start(), "README.md 是英文的，中文写进 README.zh-Hans.md")
        # 有这种语言的配图时都要用它，没有时先用英文的。
        images = f"resources/screenshots/{language if (ROOT / 'resources/screenshots' / language).exists() else 'en'}/"
        for match in re.finditer(r"!\[[^\]]*\]\((resources/screenshots/[^)]+)\)", text):
            if not match[1].startswith(images):
                report(path, text, match.start(), f"配图要用 {images} 里的 / Use the images in {images}")
        if names := OTHER_NAMES.get(str(path)):
            check_quotes(path, text, names, dict(languages[Path(f"translations/{language}.json")]).values())
        for (offset, part), (_, expected) in zip(parts(text), english):
            if part != expected:
                report(
                    path,
                    text,
                    offset,
                    f"和 README.md 的结构从这里开始不一样：这里是 {part}，README.md 里是 {expected}。"
                    f" / From here on, the structure differs from README.md: this is {part}, but README.md has {expected}.",
                )
                break


def check_quotes(path, text, names, shown):
    # 提示里冒号前面的是名称。
    names = names | set(shown) | {value.split(mark)[0] for value in shown for mark in (": ", "：")}
    # %1、%2 换成了数字、文件名等内容。只有占位符的什么都能匹配，不算。
    patterns = [
        re.compile(".+".join(map(re.escape, parts))) for value in shown if len(parts := re.split(r"%\d", value)) > 1 and any(parts)
    ]
    for match in re.finditer(r"“([^”]+)”", text):
        for name in match[1].split(" → "):
            if name not in names and not any(pattern.fullmatch(name) for pattern in patterns):
                report(
                    path,
                    text,
                    match.start(),
                    f"界面上没有“{name}”，改成现在的文字。它是系统或其他程序里的名称时，加进 scripts/lint.py 的 OTHER_NAMES",
                )


def check_wording(files):
    for path in files:
        if path.name not in {"zh-Hans.json", "README.zh-Hans.md"}:
            continue
        text = (ROOT / path).read_text()
        for word, replacement in REPLACED_WORDS.items():
            for match in re.finditer(word, text):
                report(path, text, match.start(), f"“{word}”用户看不懂，写“{replacement}”")


def check_installer():
    """Windows 的安装界面跟随系统语言，没有对应的语言时用列在最前面的英文。"""
    path = Path("cmake/windows/Stasis.iss")
    text = (ROOT / path).read_text()
    first = re.search(r'^\[Languages\]\s*Name: "(\w+)"', text, re.M)
    if first[1] != "english":
        report(path, text, first.start(1), "英文要列在最前面，系统是其他语言时才会用英文")
    for setting in ("ShowLanguageDialog=no", "UsePreviousLanguage=no"):
        if not re.search(rf"^{setting}$", text, re.M):
            report(path, text, 0, f"要写 {setting}，安装界面才会每次都跟随系统语言")


def main():
    files = project_files()
    sources = [path for path in files if path.suffix in {".cpp", ".h", ".mm"}]
    colors = (ROOT / "src/ui/Colors.h").read_text()
    preset_colors = {value.lower() for value in re.findall(r"fromRgb\(0x([0-9a-fA-F]{6})\)", colors)}

    languages = {path: read_texts(path) for path in files if path.parts[0] == "translations"}
    if errors:
        print("\n".join(errors))
        return True
    keys = {key for key, _ in languages[ENGLISH]}
    # 麦克风的说明写进 Info.plist，在 CMakeLists.txt 里用。
    literals = set(re.findall(r"[\w.]+", (ROOT / "CMakeLists.txt").read_text()))

    check_format(sources)
    for path in sources:
        if path.parts[0] == "src":
            check_source(path, preset_colors, keys)
            literals.update(match["text"] for match in TOKEN.finditer((ROOT / path).read_text()) if match["text"])
        elif path.parts[0] == "tests":
            check_test(path)
    check_translations(languages, literals)
    primary_color = "#" + re.search(r"kPrimaryColor = QColor::fromRgb\(0x([0-9a-f]{6})\)", colors)[1]
    for path in files:
        if path.parts[:2] == ("resources", "icons"):
            check_icon(path, primary_color)
    check_docs(files)
    check_readmes(files, languages)
    check_wording(files)
    check_installer()

    print("\n".join(errors) or "没有发现问题")
    return bool(errors)


if __name__ == "__main__":
    sys.exit(main())
