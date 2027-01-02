#!/usr/bin/env python3
"""检查构建好的 Stasis.app 里由系统显示的文字，每种语言都要有。由 ctest 运行。

用法：bundle.py <Stasis.app>
"""

import json
import plistlib
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# 系统问用户能不能使用麦克风、能不能连接局域网时显示的文字，在 Info.plist 和 translations/ 里的键。
KEYS = {
    "NSMicrophoneUsageDescription": "recording.microphone.purpose",
    "NSLocalNetworkUsageDescription": "settings.backup.localNetwork.purpose",
}


def main():
    contents = Path(sys.argv[1]) / "Contents"
    info = plistlib.loads((contents / "Info.plist").read_bytes())
    languages = {path.stem: json.loads(path.read_text()) for path in ROOT.glob("translations/*.json")}
    # 没有用户的语言时，系统用 CFBundleDevelopmentRegion 的，没有翻译时用 Info.plist 里的。
    expected = {
        "CFBundleDevelopmentRegion": "en",
        "CFBundleLocalizations": sorted(languages),
        **{info_key: languages["en"][text_key] for info_key, text_key in KEYS.items()},
    }
    actual = {key: info.get(key) for key in expected}
    actual["CFBundleLocalizations"] = sorted(actual["CFBundleLocalizations"] or [])
    for language, texts in languages.items():
        file = contents / f"Resources/{language}.lproj/InfoPlist.strings"
        shown = (
            json.loads(subprocess.check_output(["plutil", "-convert", "json", "-o", "-", file])) if file.exists() else {}
        )
        for info_key, text_key in KEYS.items():
            expected[f"{language} 的 {info_key}"] = texts.get(text_key)
            actual[f"{language} 的 {info_key}"] = shown.get(info_key)
    errors = [
        f"{contents.parent.name}: {name}应该是 {value}，实际是 {actual[name]}，检查 CMakeLists.txt"
        for name, value in expected.items()
        if actual[name] != value
    ]
    print("\n".join(errors) or "没有发现问题")
    return bool(errors)


if __name__ == "__main__":
    sys.exit(main())
