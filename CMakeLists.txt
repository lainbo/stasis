cmake_minimum_required(VERSION 3.25)

if(APPLE)
    # 只支持 Apple 芯片。ScreenCaptureKit 的截图接口要求 macOS 14，Homebrew 的 Qt 6.12 要求 macOS 14.4。
    set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "")
    set(CMAKE_OSX_DEPLOYMENT_TARGET 14.4 CACHE STRING "")
endif()

project(Stasis VERSION 0.1.0 LANGUAGES CXX)

if(NOT APPLE)
    message(FATAL_ERROR "Stasis 目前只实现了 macOS 版本")
endif()
enable_language(OBJCXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OBJCXX_STANDARD 20)
set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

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

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
qt_standard_project_setup()
add_compile_options(-Wall -Wextra)
include_directories(src)

# 源文件和图标按目录收集，新增的文件会自动加入构建。
# annotation 只链接 Qt6::Gui，引用界面控件时编译会失败。
file(GLOB annotation_sources CONFIGURE_DEPENDS src/annotation/*.cpp src/annotation/*.h)
qt_add_library(StasisAnnotation STATIC ${annotation_sources})
target_link_libraries(StasisAnnotation PUBLIC Qt6::Gui)

# 截图界面。只用到 platform 的接口，Stasis 和端到端测试各自提供实现。
file(GLOB core_sources CONFIGURE_DEPENDS
    src/capture/*.cpp src/capture/*.h
    src/output/*.cpp src/output/*.h
    src/ui/*.cpp src/ui/*.h
)
qt_add_library(StasisCore STATIC ${core_sources})
target_link_libraries(StasisCore PUBLIC StasisAnnotation Qt6::Widgets)
# 长截图每秒要比较几十帧画面。不优化时慢好几倍，所以 Debug 构建里也优化。
set_source_files_properties(src/capture/ScrollStitcher.cpp PROPERTIES COMPILE_OPTIONS -O2)

file(GLOB icons CONFIGURE_DEPENDS RELATIVE "${CMAKE_SOURCE_DIR}" resources/icons/*.svg)
qt_add_resources(StasisCore resources PREFIX / BASE resources FILES ${icons})

file(GLOB app_sources CONFIGURE_DEPENDS
    src/main.cpp
    src/app/*.cpp src/app/*.h
    src/platform/*.h
    src/platform/macos/*.mm
)
qt_add_executable(Stasis MACOSX_BUNDLE ${app_sources})
target_compile_options(Stasis PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
target_link_libraries(Stasis PRIVATE
    StasisCore
    "-framework AppKit"
    "-framework ApplicationServices"
    "-framework Carbon"
    "-framework CoreGraphics"
    "-framework CoreMedia"
    "-framework CoreText"
    "-framework ScreenCaptureKit"
    "-framework VideoToolbox"
)

set_target_properties(Stasis PROPERTIES
    OUTPUT_NAME Stasis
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

# debug 预设打开。用 cmake --workflow --preset debug 一次完成构建和全部检查。
if(BUILD_TESTING)
    enable_testing()
    # 记录界面代码运行到了哪里，由 tests/coverage.py 检查。只有测试需要记录，Stasis.app 的记录丢弃。
    set(coverage_options -fprofile-instr-generate=/dev/null -fcoverage-mapping)
    target_compile_options(StasisAnnotation PRIVATE ${coverage_options})
    target_compile_options(StasisCore PRIVATE ${coverage_options})
    target_link_options(StasisCore INTERFACE -fprofile-instr-generate)
    add_subdirectory(tests)
endif()
