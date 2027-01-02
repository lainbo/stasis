cmake_minimum_required(VERSION 3.25)

if(APPLE)
    # 只支持 Apple 芯片。
    set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "")
    set(CMAKE_OSX_DEPLOYMENT_TARGET 15.2 CACHE STRING "")
endif()

project(Stasis VERSION 1.24.0 LANGUAGES CXX)

if(NOT APPLE AND NOT WIN32)
    message(FATAL_ERROR "Stasis 只支持 macOS 和 Windows")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(MSVC)
    # 默认的 /Od 和 /RTC1 不能和下面单独优化的文件一起用。不写时也是不优化。
    set(CMAKE_CXX_FLAGS_DEBUG "/Zi")
    # 调试版的 Qt 和 C++ 标准库慢一倍多，所以 Debug 构建里也用正式版的，和 macOS 上一样。最后的空项给不分版本的库用。
    set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
    set(CMAKE_MAP_IMPORTED_CONFIG_DEBUG "RelWithDebInfo;Release;")
    # 源文件的完整路径会写进程序，里面可能有本机的用户名，只留下项目里的部分。SVT-AV1 会改掉 CMAKE_C_FLAGS，所以不加在那里。
    cmake_path(NATIVE_PATH CMAKE_SOURCE_DIR source_dir)
    add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:/d1trimfile:${source_dir}>")
endif()

if(APPLE)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 20)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)

    set(STASIS_BUNDLE_ID "com.stasis.Stasis" CACHE STRING "macOS 应用的 Bundle Identifier")
    # 签名身份默认是 scripts/create-local-signing-identity.sh 创建的证书。
    # 录屏权限跟着签名走，找不到证书时要停下来：换成临时签名（-）也能构建，但已经授予的权限会失效。
    set(STASIS_CODESIGN_IDENTITY "Stasis Local Development" CACHE STRING "codesign 使用的签名身份")
    if(NOT STASIS_CODESIGN_IDENTITY STREQUAL "-")
        execute_process(
            COMMAND security find-certificate -c "${STASIS_CODESIGN_IDENTITY}"
            RESULT_VARIABLE identity_missing OUTPUT_QUIET ERROR_QUIET
        )
        if(identity_missing)
            message(FATAL_ERROR
                "钥匙串里找不到签名证书“${STASIS_CODESIGN_IDENTITY}”。\n"
                "还没创建过证书：运行 scripts/create-local-signing-identity.sh。\n"
                "已经创建过：当前环境读不到登录钥匙串（例如在沙盒里），换到本机终端里构建。\n"
                "只构建和运行测试，不使用 Stasis.app：加上 -DSTASIS_CODESIGN_IDENTITY=-")
        endif()
    endif()
    message(STATUS "代码签名身份：${STASIS_CODESIGN_IDENTITY}")
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Concurrent Svg Widgets)
qt_standard_project_setup()
# 打开 WebP 图片用的插件，缺少时程序照样能构建，只是打不开。
if(NOT TARGET Qt6::QWebpPlugin)
    message(FATAL_ERROR "找不到 Qt 的 WebP 插件，运行 brew bundle 安装 qtimageformats。")
endif()

# 运行文字识别模型的库，第一次配置时下载官方编译好的版本，开发和发布用同一份。
# 升级前先看它的 Privacy.md：1.29 起的官方版本会把使用数据发给微软，不能用。Windows 的一直会发，由 TextRecognizer.cpp 关掉。
include(FetchContent)
if(WIN32)
    set(onnxruntime_package onnxruntime-win-x64-1.28.3.zip)
    set(onnxruntime_hash 1d6fab48e85f948436af7c8c971d2c145cf224e2c444755dec894f8b0de11a83)
    set(onnxruntime_library onnxruntime.dll)
else()
    set(onnxruntime_package onnxruntime-osx-arm64-1.28.3.tgz)
    set(onnxruntime_hash c436bd9f47dbce6f6311ccc21de97f829b3c862c09d24aa321958cb72f0a1d32)
    set(onnxruntime_library libonnxruntime.1.dylib)
endif()
FetchContent_Declare(onnxruntime
    URL "https://github.com/microsoft/onnxruntime/releases/download/v1.28.3/${onnxruntime_package}"
    URL_HASH "SHA256=${onnxruntime_hash}"
)
FetchContent_MakeAvailable(onnxruntime)
add_library(onnxruntime SHARED IMPORTED)
set_target_properties(onnxruntime PROPERTIES
    IMPORTED_LOCATION "${onnxruntime_SOURCE_DIR}/lib/${onnxruntime_library}"
    INTERFACE_INCLUDE_DIRECTORIES "${onnxruntime_SOURCE_DIR}/include"
)
if(WIN32)
    set_property(TARGET onnxruntime PROPERTY IMPORTED_IMPLIB "${onnxruntime_SOURCE_DIR}/lib/onnxruntime.lib")
    # Windows 自带一个旧版的 onnxruntime.dll，要把用到的放在程序旁边才会先找到它。
    function(copy_onnxruntime target)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:onnxruntime>" "$<TARGET_FILE_DIR:${target}>"
            VERBATIM
        )
    endfunction()
endif()

# 录屏保存成 WebM 时用的 AV1 编码器和封装库，第一次配置时下载源码，编译进程序里。
FetchContent_Declare(svtav1
    URL https://gitlab.com/AOMediaCodec/SVT-AV1/-/archive/v4.3.0/SVT-AV1-v4.3.0.tar.gz
    URL_HASH SHA256=95ce8fc2381ba707e65ac8b9b2e165915bfbe9cd4d2f7b0f58d64ce31bd98f6d
)
if(WIN32)
    # x64 上的 SVT-AV1 有一部分是汇编，要用 NASM 编译。
    FetchContent_Declare(nasm
        URL https://www.nasm.us/pub/nasm/releasebuilds/2.16.03/win64/nasm-2.16.03-win64.zip
        URL_HASH SHA256=3ee4782247bcb874378d02f7eab4e294a84d3d15f3f6ee2de2f47a46aa7226e6
    )
    FetchContent_MakeAvailable(nasm)
    set(CMAKE_ASM_NASM_COMPILER "${nasm_SOURCE_DIR}/nasm.exe")
endif()
# 识别二维码的库，第一次配置时下载源码，编译进程序里。
FetchContent_Declare(zxing
    URL https://github.com/zxing-cpp/zxing-cpp/releases/download/v3.2.2/zxing-cpp-3.2.2.tar.gz
    URL_HASH SHA256=b862b3207e482f9259be0f9bde70c009e632969d0caf35807143c80153182dfb
    SOURCE_SUBDIR core
)
# 保存 WebP 用的编码器，第一次配置时下载源码，编译进程序里。
FetchContent_Declare(webp
    URL https://storage.googleapis.com/downloads.webmproject.org/releases/webp/libwebp-1.6.0.tar.gz
    URL_HASH SHA256=e4ab7009bf0629fd11982d4c2aa83964cf244cffba7347ecd39019a9e38c4564
)
# 保存 AVIF 用的库，用上面的 SVT-AV1 编码。第一次配置时下载源码，编译进程序里。
FetchContent_Declare(avif
    URL https://github.com/AOMediaCodec/libavif/archive/refs/tags/v1.4.2.tar.gz
    URL_HASH SHA256=2b645287340ba5a631d268b551dc2d72bd73ac33335962dd36dcdb6d8366921d
)
block()
    # 不优化时编码跟不上屏幕，识别二维码和保存图片也慢，所以 Debug 构建里也用优化过的。
    set(CMAKE_BUILD_TYPE Release)
    set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)
    set(CMAKE_AUTOMOC OFF)
    set(CMAKE_AUTOUIC OFF)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTING OFF)
    set(BUILD_APPS OFF)
    set(LOG_QUIET ON)
    if(MSVC)
        # 关掉日志的宏在旧的预处理器里展开出错。
        string(APPEND CMAKE_C_FLAGS " /Zc:preprocessor")
    endif()
    # 只识别二维码，不要其他条码。端到端测试还用它画二维码。
    foreach(format 1D AZTEC DATAMATRIX MAXICODE PDF417)
        set(ZXING_ENABLE_${format} OFF)
    endforeach()
    set(ZXING_WRITERS OLD)
    # 只用编码的库，不要它的命令行工具。
    foreach(tool ANIM_UTILS CWEBP DWEBP GIF2WEBP IMG2WEBP VWEBP WEBPINFO WEBPMUX EXTRAS)
        set(WEBP_BUILD_${tool} OFF)
    endforeach()
    set(AVIF_CODEC_SVT SYSTEM)
    set(AVIF_LIBYUV OFF)
    FetchContent_MakeAvailable(svtav1 zxing webp avif)
    # libavif 从 svt-av1 文件夹里引用 SVT-AV1 的头文件，和安装以后的位置一样，源码里没有这个文件夹。
    file(COPY "${svtav1_SOURCE_DIR}/Source/API/" DESTINATION "${CMAKE_BINARY_DIR}/svtav1-include/svt-av1")
    target_include_directories(avif_obj PRIVATE "${CMAKE_BINARY_DIR}/svtav1-include")
endblock()
# 它自己的 CMakeLists.txt 会改掉整个项目的编译选项，所以只下载，在这里编译用到的文件。
FetchContent_Declare(libwebm
    URL https://github.com/webmproject/libwebm/archive/refs/tags/libwebm-1.0.0.32.tar.gz
    URL_HASH SHA256=7fd5e085bda9f8031cf2ad2a1e52d9b7b29cba9c0b96ad2ce794ce89e4249eb8
    SOURCE_SUBDIR none
)
FetchContent_MakeAvailable(libwebm)
add_library(webm STATIC
    "${libwebm_SOURCE_DIR}/mkvmuxer/mkvmuxer.cc"
    "${libwebm_SOURCE_DIR}/mkvmuxer/mkvmuxerutil.cc"
    "${libwebm_SOURCE_DIR}/mkvmuxer/mkvwriter.cc"
    # 端到端测试用这两个文件读录好的视频。
    "${libwebm_SOURCE_DIR}/mkvparser/mkvparser.cc"
    "${libwebm_SOURCE_DIR}/mkvparser/mkvreader.cc"
)
target_include_directories(webm SYSTEM PUBLIC "${libwebm_SOURCE_DIR}")
set_target_properties(webm PROPERTIES AUTOMOC OFF COMPILE_WARNING_AS_ERROR OFF)
# 校验更新清单的签名用的 ML-DSA-65，只编译校验的部分。它没有 CMakeLists.txt，所以在这里编译。
FetchContent_Declare(mldsa
    URL https://github.com/pq-code-package/mldsa-native/archive/refs/tags/v2.1.0.tar.gz
    URL_HASH SHA256=6983c47f9df878dc327d09bf512ccbf092b8077f8dcde8c7c4c43935f5220a5f
)
FetchContent_MakeAvailable(mldsa)
enable_language(C)
add_library(mldsa STATIC "${mldsa_SOURCE_DIR}/mldsa/mldsa_native.c")
target_compile_definitions(mldsa PUBLIC
    MLD_CONFIG_PARAMETER_SET=65 MLD_CONFIG_NAMESPACE_PREFIX=mldsa65
    MLD_CONFIG_NO_KEYPAIR_API MLD_CONFIG_NO_SIGN_API)
target_include_directories(mldsa SYSTEM PUBLIC "${mldsa_SOURCE_DIR}/mldsa")
set_target_properties(mldsa PROPERTIES AUTOMOC OFF COMPILE_WARNING_AS_ERROR OFF)

if(WIN32)
    # Windows 没有自带 Opus 编码器，WebM 里的声音用官方的，编译进程序里。
    FetchContent_Declare(opus
        URL https://downloads.xiph.org/releases/opus/opus-1.6.1.tar.gz
        URL_HASH SHA256=6ffcb593207be92584df15b32466ed64bbec99109f007c82205f0194572411a1
    )
    block()
        set(CMAKE_BUILD_TYPE Release)
        set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)
        set(CMAKE_AUTOMOC OFF)
        set(CMAKE_AUTOUIC OFF)
        set(BUILD_SHARED_LIBS OFF)
        set(BUILD_TESTING OFF)
        FetchContent_MakeAvailable(opus)
    endblock()
endif()

if(MSVC)
    add_compile_options(/W4)
    set(optimize /O2)
else()
    add_compile_options(-Wall -Wextra)
    set(optimize -O2)
endif()
include_directories(src)

# 源文件和图标按目录收集，新增的文件会自动加入构建。
# annotation 只链接 Qt6::Gui，引用界面控件时编译会失败。
file(GLOB annotation_sources CONFIGURE_DEPENDS src/annotation/*.cpp src/annotation/*.h)
qt_add_library(StasisAnnotation STATIC ${annotation_sources})
target_link_libraries(StasisAnnotation PUBLIC Qt6::Gui)

# 截图界面。只用到 platform 的接口，Stasis 和端到端测试各自提供实现。
file(GLOB core_sources CONFIGURE_DEPENDS
    src/capture/*.cpp src/capture/*.h
    src/collage/*.cpp src/collage/*.h
    src/config/*.cpp src/config/*.h
    src/ocr/*.cpp src/ocr/*.h
    src/output/*.cpp src/output/*.h
    src/recording/*.cpp src/recording/*.h
    src/settings/*.cpp src/settings/*.h
    src/trim/*.cpp src/trim/*.h
    src/ui/*.cpp src/ui/*.h
    src/update/*.cpp src/update/*.h
)
qt_add_library(StasisCore STATIC ${core_sources})
target_link_libraries(StasisCore
    PUBLIC StasisAnnotation Qt6::Widgets
    PRIVATE Qt6::Concurrent Qt6::Svg avif libwebpmux mldsa onnxruntime SvtAv1Enc webm webp ZXing
)
# 长截图和录屏每秒要处理几十帧画面，文字识别要逐个像素处理图片。不优化时慢好几倍，所以 Debug 构建里也优化。
set_source_files_properties(
    src/capture/ScrollStitcher.cpp
    src/collage/Overlap.cpp
    src/ocr/TextRecognizer.cpp
    src/recording/FrameEffects.cpp
    src/recording/GifWriter.cpp
    src/recording/WebmWriter.cpp
    PROPERTIES
        COMPILE_OPTIONS ${optimize}
        # 预编译头没有优化，MSVC 用了它就会忽略这里的优化选项。
        SKIP_PRECOMPILE_HEADERS ON
)

file(GLOB icons CONFIGURE_DEPENDS RELATIVE "${CMAKE_SOURCE_DIR}" resources/icons/*.svg)
# Stasis.ico 显示在设置的“关于”里。
qt_add_resources(StasisCore resources PREFIX / BASE resources FILES ${icons} resources/Stasis.ico)

# 界面文字，每种语言一个文件，新增的文件会自动加入构建，出现在设置的“语言”里。
file(GLOB translations CONFIGURE_DEPENDS RELATIVE "${CMAKE_SOURCE_DIR}" translations/*.json)
qt_add_resources(StasisCore translations PREFIX / FILES ${translations})

# 文字识别的模型，一共 31 MB，第一次配置时下载，编译进程序里。地址里写明版本，内容不会变。
function(add_ocr_model name repository revision file hash)
    set(path "${CMAKE_BINARY_DIR}/models/${name}")
    file(DOWNLOAD "https://huggingface.co/PaddlePaddle/${repository}/resolve/${revision}/${file}" "${path}"
        EXPECTED_HASH SHA256=${hash})
    set_source_files_properties("${path}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
    # 模型压缩不了多少，不压缩时可以直接从程序里读取，不占用额外的内存。
    qt_add_resources(StasisCore "model_${name}" BIG_RESOURCES PREFIX /models FILES "${path}" OPTIONS --no-compress)
endfunction()
add_ocr_model(detection.onnx PP-OCRv6_small_det_onnx 28fe5895c24fd108c19eb3e8479f4ab385fbfc62 inference.onnx
    d73e0058b7a8086bbd57f3d10b8bcd4ff95363f67e06e2762b5e814fe9c9410e)
add_ocr_model(recognition.onnx PP-OCRv6_small_rec_onnx b8f84f0b80c529de40b4fbb3544b84fa7233a513 inference.onnx
    5435fd747c9e0efe15a96d0b378d5bd157e9492ed8fd80edf08f30d02fa24634)
add_ocr_model(recognition.yml PP-OCRv6_small_rec_onnx b8f84f0b80c529de40b4fbb3544b84fa7233a513 inference.yml
    ab078671bb49f06228eadccd34f1bb501e157f7a047095ffb943ba81512c77d1)

if(MSVC)
    # MSVC 解析 Qt 的头文件很慢，每个文件都要好几秒，所以只解析一次。macOS 上不用，少写了头文件时会在那里报错。
    target_precompile_headers(StasisCore PRIVATE <QtWidgets>)
endif()

if(APPLE)
    file(GLOB app_sources CONFIGURE_DEPENDS
        src/main.cpp
        src/app/*.cpp src/app/*.h
        src/platform/*.h
        src/platform/macos/*.mm
    )
    # 由 resources/logo-macos.svg 生成。改图后渲染成 1024×1024 的透明图片，再用 iconutil 合成。
    # 不放 16 和 32 像素的版本，macOS 会给它们套上灰底；没有时系统从大图缩小，显示正常。
    set(app_icon "${CMAKE_SOURCE_DIR}/resources/Stasis.icns")
    set_source_files_properties("${app_icon}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    # 系统问用户能不能使用麦克风、能不能连接局域网时显示的文字，也写在 translations/ 里。
    # 没有翻译的语言用 Info.plist 里的英文。
    foreach(file IN LISTS translations)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
        cmake_path(GET file STEM language)
        string(APPEND bundle_languages "<string>${language}</string>")
        file(READ "${file}" texts)
        set(strings "")
        foreach(item NSMicrophoneUsageDescription=recording.microphone.purpose
                     NSLocalNetworkUsageDescription=settings.backup.localNetwork.purpose)
            string(REPLACE "=" ";" item "${item}")
            list(GET item 0 info_key)
            list(GET item 1 text_key)
            string(JSON purpose ERROR_VARIABLE untranslated GET "${texts}" ${text_key})
            if(NOT untranslated)
                string(REPLACE "\"" "\\\"" purpose "${purpose}")
                string(APPEND strings "${info_key} = \"${purpose}\";\n")
            endif()
        endforeach()
        if(strings)
            set(info_strings "${CMAKE_BINARY_DIR}/translations/${language}.lproj/InfoPlist.strings")
            file(CONFIGURE OUTPUT "${info_strings}" CONTENT "@strings@" @ONLY)
            set_source_files_properties("${info_strings}" PROPERTIES
                MACOSX_PACKAGE_LOCATION "Resources/${language}.lproj")
            list(APPEND bundle_strings "${info_strings}")
        endif()
    endforeach()
    file(READ translations/en.json texts)
    string(JSON microphone_purpose GET "${texts}" recording.microphone.purpose)
    string(JSON local_network_purpose GET "${texts}" settings.backup.localNetwork.purpose)
    qt_add_executable(Stasis MACOSX_BUNDLE ${app_sources} "${app_icon}" ${bundle_strings})
    target_compile_options(Stasis PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
    target_link_libraries(Stasis PRIVATE
        StasisCore
        "-framework AppKit"
        "-framework ApplicationServices"
        "-framework AVFoundation"
        "-framework Carbon"
        "-framework CoreGraphics"
        "-framework CoreMedia"
        "-framework CoreText"
        "-framework CoreVideo"
        "-framework QuartzCore"
        "-framework ScreenCaptureKit"
        "-framework Security"
        "-framework ServiceManagement"
        "-framework VideoToolbox"
    )

    set_target_properties(Stasis PROPERTIES
        OUTPUT_NAME Stasis
        # 只换图标或系统显示的文字时也要重新链接，这样才会重新签名。
        LINK_DEPENDS "${app_icon};${bundle_strings}"
        MACOSX_BUNDLE_ICON_FILE Stasis.icns
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/cmake/macos/Info.plist.in"
        MACOSX_BUNDLE_GUI_IDENTIFIER "${STASIS_BUNDLE_ID}"
        MACOSX_BUNDLE_BUNDLE_NAME Stasis
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    )

    # 链接会覆盖原来的程序。先试签一个文件，不能签名时在这里停下，保留原来能用的 Stasis.app。
    set(signing_probe "${CMAKE_CURRENT_BINARY_DIR}/signing-probe")
    add_custom_command(TARGET Stasis PRE_LINK
        COMMAND "${CMAKE_COMMAND}" -E copy /usr/bin/true "${signing_probe}"
        COMMAND codesign --force --sign "${STASIS_CODESIGN_IDENTITY}" "${signing_probe}"
        VERBATIM
    )
    # 屏幕录制权限按代码签名识别应用，签名身份不变，重新构建后权限才会保留。
    add_custom_command(TARGET Stasis POST_BUILD
        COMMAND codesign --force --sign "${STASIS_CODESIGN_IDENTITY}"
                --identifier "${STASIS_BUNDLE_ID}" "$<TARGET_BUNDLE_DIR:Stasis>"
        VERBATIM
    )
else()
    file(GLOB app_sources CONFIGURE_DEPENDS
        src/main.cpp
        src/app/*.cpp src/app/*.h
        src/platform/*.h
        src/platform/windows/*.cpp src/platform/windows/*.h
    )
    # 由 resources/logo.svg 生成。Qt 画不全它的投影和裁切，改图后用浏览器渲染成 1024×1024 的透明图片，
    # 裁掉四周的空白再缩小，Windows 的图标要占满画布。
    set(app_icon "${CMAKE_SOURCE_DIR}/resources/Stasis.ico")
    configure_file(cmake/windows/Stasis.rc.in Stasis.rc @ONLY)
    set_property(SOURCE "${CMAKE_CURRENT_BINARY_DIR}/Stasis.rc" APPEND PROPERTY OBJECT_DEPENDS "${app_icon}")

    qt_add_executable(Stasis WIN32 ${app_sources} "${CMAKE_CURRENT_BINARY_DIR}/Stasis.rc")
    # windows.h 默认把 min 和 max 定义成宏，和标准库的冲突。
    target_compile_definitions(Stasis PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    # 只传给用到它的文件，改版本号时其他文件不用重新编译。
    set_source_files_properties(src/main.cpp PROPERTIES COMPILE_DEFINITIONS STASIS_VERSION="${PROJECT_VERSION}")
    target_link_libraries(Stasis PRIVATE
        StasisCore Qt6::Concurrent Qt6::Svg opus
        d2d1 d3d11 dwmapi dwrite dxgi mfplat mfplay mfreadwrite mfuuid mmdevapi shcore uiautomationcore windowsapp
    )
    target_precompile_headers(Stasis PRIVATE <QtWidgets>)
    # 程序和它用到的库单独放一个文件夹，整个复制走也能运行。
    set_target_properties(Stasis PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Stasis")
    copy_onnxruntime(Stasis)
    add_custom_command(TARGET Stasis POST_BUILD
        COMMAND "$<TARGET_FILE:Qt6::windeployqt>" --release --verbose 0 --no-translations --no-opengl-sw
                --no-system-d3d-compiler --no-system-dxc-compiler --no-compiler-runtime
                --skip-plugin-types generic,networkinformation,tls "$<TARGET_FILE:Stasis>"
        VERBATIM
    )
endif()

# 作者的公钥，用来确认更新清单是作者发布的。端到端测试有自己的一份，对应测试用的私钥。
qt_add_resources(Stasis update_key PREFIX / BASE resources FILES resources/update-key.pub)

# debug 预设打开。用 cmake --workflow --preset debug 一次完成构建和全部检查。
if(BUILD_TESTING)
    enable_testing()
    if(APPLE)
        # 记录界面代码运行到了哪里，由 tests/coverage.py 检查。只有测试需要记录，Stasis.app 的记录丢弃。
        set(coverage_options -fprofile-instr-generate=/dev/null -fcoverage-mapping)
        target_compile_options(StasisAnnotation PRIVATE ${coverage_options})
        target_compile_options(StasisCore PRIVATE ${coverage_options})
        target_link_options(StasisCore INTERFACE -fprofile-instr-generate)
    endif()
    add_subdirectory(tests)
endif()
