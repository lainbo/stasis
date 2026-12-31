#Requires -Version 7
# 生成可以发给别人的安装包 build\Stasis-<版本号>-Setup.exe。
# 在 VS 2022 的“x64 Native Tools Command Prompt”里用 pwsh 运行，环境变量 CMAKE_PREFIX_PATH 是官方 Qt 的文件夹。
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
Set-Location (Split-Path $PSScriptRoot)

# 去掉以前构建留下的，重新链接时会再放进去。
Remove-Item -Recurse build\release\Stasis, build\package -ErrorAction Ignore
# 沿用上次的检测结果和编译好的文件，只编译改过的部分。Qt 每次重新查找，换了版本也不会用错。
cmake --preset release -U 'Qt6*'
cmake --build --preset release

$app = "$PWD\build\package\Stasis"
Copy-Item -Recurse build\release\Stasis (New-Item -ItemType Directory build\package)
# 微软的 C++ 运行库，不是每台电脑都装了。
Copy-Item "$env:VCToolsRedistDir\x64\Microsoft.VC*.CRT\*.dll" $app

$cache = Get-Content build\release\CMakeCache.txt
$qt = ($cache -match '^Qt6_DIR:') -replace '^.*?=' -replace '/lib/cmake/Qt6$'
$version = ($cache -match '^CMAKE_PROJECT_VERSION:') -replace '^.*?='
$deps = 'build\release\_deps'
$licenses = New-Item -ItemType Directory "$app\Licenses"
Copy-Item resources\licenses\* $licenses
Copy-Item LICENSE "$licenses\Stasis.txt"
Copy-Item $deps\onnxruntime-src\LICENSE "$licenses\ONNXRuntime.txt"
Copy-Item $deps\onnxruntime-src\ThirdPartyNotices.txt "$licenses\ONNXRuntime-ThirdPartyNotices.txt"
Copy-Item $deps\opus-src\COPYING "$licenses\Opus.txt"
Get-Content $deps\svtav1-src\LICENSE.md, $deps\svtav1-src\LICENSE-BSD2.md, $deps\svtav1-src\PATENTS.md | Set-Content "$licenses\SVT-AV1.txt"
Get-Content $deps\libwebm-src\LICENSE.TXT, $deps\libwebm-src\PATENTS.TXT | Set-Content "$licenses\libwebm.txt"
Get-Content $deps\webp-src\COPYING, $deps\webp-src\PATENTS | Set-Content "$licenses\libwebp.txt"
Copy-Item $deps\avif-src\LICENSE "$licenses\libavif.txt"
Copy-Item $deps\mldsa-src\LICENSE "$licenses\mldsa-native.txt"
foreach ($module in 'qtbase', 'qtimageformats', 'qtsvg') {
    Copy-Item "$qt\sbom\$module-6.12.1.spdx" "$licenses\$module.spdx"
}

# 每个程序文件都只能用 Windows 自带的和安装包里的库。
$packaged = (Get-ChildItem $app -Recurse -File).Name
foreach ($file in Get-ChildItem $app -Recurse -Include *.exe, *.dll) {
    foreach ($library in (dumpbin /nologo /dependents $file) -match '^\s+\S+\.dll$' | ForEach-Object Trim) {
        if ($library -in $packaged -or $library -like 'api-ms-win-*') { continue }
        # C++ 运行库也会在 System32 里，那是别的程序装的。
        $system = Get-Item "$env:SystemRoot\System32\$library" -ErrorAction Ignore
        if (-not $system -or $system.VersionInfo.ProductName -like '*Visual Studio*') {
            throw "$($file.Name) 用到了安装包以外的 $library"
        }
    }
}

# 制作安装包的工具，解压到 build 里直接用，不安装到系统里。
$inno = "$PWD\build\innosetup-7.1.1"
if (-not (Test-Path "$inno\ISCC.exe")) {
    Invoke-WebRequest https://github.com/jrsoftware/issrc/releases/download/is-7_1_1/innosetup-7.1.1-x64.exe -OutFile "$inno.exe"
    if ((Get-FileHash "$inno.exe").Hash -ne '8a5a6711c3766a6e5fb74f280ba0e3551e719ce94538d901fdbd1f8f9920b3f0') {
        throw '下载的 Inno Setup 和官方发布的不一样'
    }
    Start-Process -Wait "$inno.exe" '/PORTABLE=1', '/CURRENTUSER', '/VERYSILENT', "/DIR=`"$inno`""
}

& "$inno\ISCC.exe" --quiet-progress "-dVersion=$version" cmake\windows\Stasis.iss
Write-Output "已生成 build\Stasis-$version-Setup.exe"
