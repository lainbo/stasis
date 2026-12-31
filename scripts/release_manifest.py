#!/usr/bin/env python3
"""用 build/ 里的安装包生成更新清单 build/latest.json 和它的签名 build/latest.json.sig，发布时和安装包一起上传，
步骤见 RELEASING.md。签名要用 OpenSSL 3.5 以上，私钥的位置可以用环境变量 STASIS_UPDATE_KEY 指定。

用法：scripts/release_manifest.py <版本号> <更新说明文件>
"""

import hashlib
import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build"
PRIVATE_KEY = os.environ.get("STASIS_UPDATE_KEY", Path.home() / ".config/stasis/update-key.pem")
# 编译进程序里的也是这一份。
PUBLIC_KEY = ROOT / "resources/update-key.pub"
# 平台名和 src/update/Updater.cpp 里的一样，文件名和 scripts/package.sh、scripts/package.ps1 生成的一样。
ENDINGS = {"macos": ".dmg", "windows": "-Setup.exe"}

if len(sys.argv) != 3:
    sys.exit(__doc__)
version, notes = sys.argv[1], Path(sys.argv[2]).read_text(encoding="utf-8")
packages = {}
for platform, ending in ENDINGS.items():
    package = BUILD / f"Stasis-{version}{ending}"
    if not package.exists():
        print(f"没有 {package.name}，这个系统的用户收不到更新", file=sys.stderr)
        continue
    content = package.read_bytes()
    packages[platform] = {
        "url": f"https://github.com/lainbo/stasis/releases/download/v{version}/{package.name}",
        "size": len(content),
        "sha256": hashlib.sha256(content).hexdigest(),
    }
if not packages:
    sys.exit(1)
manifest = {"version": version, "notes": notes, "packages": packages}
latest = BUILD / "latest.json"
latest.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
signature = BUILD / "latest.json.sig"
# 重新签名失败时，不留下以前的签名。
signature.unlink(missing_ok=True)
sign = ["openssl", "pkeyutl", "-sign", "-inkey", PRIVATE_KEY, "-in", latest, "-out", signature]
if subprocess.run(sign).returncode:
    sys.exit("签名失败，更新清单不能发布")
verify = ["openssl", "pkeyutl", "-verify", "-pubin", "-inkey", PUBLIC_KEY, "-in", latest, "-sigfile", signature]
if subprocess.run(verify, stdout=subprocess.DEVNULL).returncode:
    signature.unlink()
    sys.exit(f"{PRIVATE_KEY} 和 {PUBLIC_KEY} 不是一对，用户收不到这次更新，更新清单不能发布")
