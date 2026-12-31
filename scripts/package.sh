#!/usr/bin/env bash
# 生成可以发给别人的安装包 build/Stasis-<版本号>.dmg。
# 用官方的 Qt，不用 Homebrew 的：Homebrew 的库只能在和本机一样新的系统上运行。
set -euo pipefail
cd "$(dirname "$0")/.."

QT_URL=https://download.qt.io/online/qtsdkrepository/mac_x64/desktop/qt6_6121/qt6_6121
QT="$PWD/build/qt-6.12.1"
WORK="$PWD/build/package"
APP="$WORK/dmg/Stasis.app"

fetch_qt() {
    local name="6.12.1-0-202611180803$1-MacOS-MacOS_26-Clang-MacOS-MacOS_26-X86_64-ARM64.7z"
    curl -fL --retry 3 -o "$QT.tmp/$1.7z" "$QT_URL/$2/$name"
    echo "$3  $QT.tmp/$1.7z" | shasum -a 256 -c
    # 系统自带的 tar 能解压 7z。
    /usr/bin/tar -xf "$QT.tmp/$1.7z" -C "$QT.tmp"
    rm "$QT.tmp/$1.7z"
}
# 以前下载的可能缺少后来才用到的模块，这时重新下载。
if [[ ! -f "$QT/sbom/qtimageformats-6.12.1.spdx" ]]; then
    rm -rf "$QT" "$QT.tmp"
    mkdir -p "$QT.tmp"
    fetch_qt qtbase qt.qt6.6121.clang_64 e62976c77ce878b1aa04eac204a5e77eafe08cba7aae7fbf545f00b7df12978c
    fetch_qt qtsvg qt.qt6.6121.clang_64 ea786535052c13deea2a54124572df363a5c29d4de0908995f13ce2130df3860
    fetch_qt qtimageformats qt.qt6.6121.addons.qtimageformats.clang_64 \
        3fb74cea5f8105f023082ddc0e4b62e6be5225cc431eab5a0c224f5a061cabd4
    mv "$QT.tmp" "$QT"
fi

# 重新配置，不沿用以前的设置，但留下编译好的文件，只编译改过的部分。--fresh 会把它们一起删掉。
rm -rf build/release/CMakeCache.txt build/release/CMakeFiles/[0-9]*
# SVT-AV1 会把源文件的完整路径写进程序，里面有本机的用户名，只留下项目里的部分。
CFLAGS="-ffile-prefix-map=$PWD/=" cmake --preset release -DCMAKE_PREFIX_PATH="$QT"
cmake --build --preset release
cached() { sed -n "s/^$1:[A-Z]*=//p" build/release/CMakeCache.txt; }
IDENTITY="$(cached STASIS_CODESIGN_IDENTITY)"
MIN_MACOS="$(cached CMAKE_OSX_DEPLOYMENT_TARGET)"

# 把用到的库复制进程序，去掉 Intel 芯片用的部分。
rm -rf "$WORK"
mkdir -p "$WORK/dmg"
cp -R build/release/Stasis.app "$WORK/"
"$QT/bin/macdeployqt" "$WORK/Stasis.app" -no-codesign
ditto --arch arm64 "$WORK/Stasis.app" "$APP"

LICENSES="$APP/Contents/Resources/Licenses"
DEPS="$PWD/build/release/_deps"
mkdir -p "$LICENSES"
cp resources/licenses/* "$LICENSES/"
cp LICENSE "$LICENSES/Stasis.txt"
cp "$DEPS/onnxruntime-src/LICENSE" "$LICENSES/ONNXRuntime.txt"
cp "$DEPS/onnxruntime-src/ThirdPartyNotices.txt" "$LICENSES/ONNXRuntime-ThirdPartyNotices.txt"
cat "$DEPS"/svtav1-src/{LICENSE,LICENSE-BSD2,PATENTS}.md >"$LICENSES/SVT-AV1.txt"
cat "$DEPS"/libwebm-src/{LICENSE,PATENTS}.TXT >"$LICENSES/libwebm.txt"
cat "$DEPS"/webp-src/{COPYING,PATENTS} >"$LICENSES/libwebp.txt"
cp "$DEPS/avif-src/LICENSE" "$LICENSES/libavif.txt"
cp "$DEPS/mldsa-src/LICENSE" "$LICENSES/mldsa-native.txt"
cp "$QT/sbom/qtbase-6.12.1.spdx" "$LICENSES/qtbase.spdx"
cp "$QT/sbom/qtimageformats-6.12.1.spdx" "$LICENSES/qtimageformats.spdx"
cp "$QT/sbom/qtsvg-6.12.1.spdx" "$LICENSES/qtsvg.spdx"

# 从里到外签名。
find "$APP/Contents/Frameworks" "$APP/Contents/PlugIns" \( -name '*.dylib' -o -name '*.framework' \) -print0 |
    xargs -0 codesign --force --sign "$IDENTITY"
codesign --force --sign "$IDENTITY" "$APP"
codesign --verify --deep --strict "$APP"

# 每个程序文件都只能用系统和安装包里的库，并且能在支持的最低版本上运行。
while IFS= read -r -d '' file; do
    build="$(vtool -show-build "$file" 2>/dev/null)" || continue
    minimum="$(awk '$1 == "minos" { print $2 }' <<<"$build")"
    if [[ "$(printf '%s\n' "$minimum" "$MIN_MACOS" | sort -V | tail -1)" != "$MIN_MACOS" ]]; then
        echo "$file 要求 macOS $minimum，高于 $MIN_MACOS" >&2
        exit 1
    fi
    if { otool -L "$file" | sed 1d; otool -l "$file" | awk '$1 == "path"'; } |
        grep -vE '^\s*(path )?(@executable_path|@loader_path|@rpath|/usr/lib|/System)[/ ]'; then
        echo "$file 用到了安装包以外的库" >&2
        exit 1
    fi
done < <(find "$APP" -type f -print0)

VERSION="$(plutil -extract CFBundleShortVersionString raw "$APP/Contents/Info.plist")"
DMG="build/Stasis-$VERSION.dmg"
ln -s /Applications "$WORK/dmg/Applications"
hdiutil create -quiet -ov -volname Stasis -srcfolder "$WORK/dmg" -format ULMO "$DMG"
echo "已生成 $DMG"
