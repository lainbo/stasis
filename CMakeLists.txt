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
# 签名身份：钥匙串里有 scripts/create-local-signing-identity.sh 创建的证书时使用它，
# 否则用临时签名（-），临时签名每次构建都会变，构建后要重新授予录屏权限。
set(STASIS_LOCAL_SIGNING_IDENTITY "Stasis Local Development")
execute_process(
    COMMAND security find-certificate -c "${STASIS_LOCAL_SIGNING_IDENTITY}"
    RESULT_VARIABLE local_identity_missing OUTPUT_QUIET ERROR_QUIET
)
if(local_identity_missing)
    set(default_codesign_identity "-")
else()
    set(default_codesign_identity "${STASIS_LOCAL_SIGNING_IDENTITY}")
endif()
set(STASIS_CODESIGN_IDENTITY "${default_codesign_identity}" CACHE STRING "codesign 使用的签名身份")
message(STATUS "代码签名身份：${STASIS_CODESIGN_IDENTITY}")

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
qt_standard_project_setup()

qt_add_executable(Stasis MACOSX_BUNDLE
    src/main.cpp

    src/annotation/Annotation.cpp
    src/annotation/Annotation.h
    src/annotation/AnnotationLayer.cpp
    src/annotation/AnnotationLayer.h
    src/annotation/LineAnnotation.cpp
    src/annotation/LineAnnotation.h
    src/annotation/Style.h

    src/app/Application.cpp
    src/app/Application.h

    src/capture/CaptureOverlay.cpp
    src/capture/CaptureOverlay.h
    src/capture/CaptureSession.cpp
    src/capture/CaptureSession.h
    src/capture/CaptureToolbar.cpp
    src/capture/CaptureToolbar.h
    src/capture/PropertyBar.cpp
    src/capture/PropertyBar.h
    src/capture/RegionSelector.cpp
    src/capture/RegionSelector.h
    src/capture/ToolState.cpp
    src/capture/ToolState.h
    src/capture/Tools.cpp
    src/capture/Tools.h

    src/output/ImageOutput.cpp
    src/output/ImageOutput.h

    src/platform/GlobalHotkey.h
    src/platform/ScreenCapture.h
    src/platform/Windowing.h

    src/ui/Alerts.cpp
    src/ui/Alerts.h
    src/ui/ColorControl.cpp
    src/ui/ColorControl.h
    src/ui/ColorPicker.cpp
    src/ui/ColorPicker.h
    src/ui/Colors.cpp
    src/ui/Colors.h
    src/ui/Panel.cpp
    src/ui/Panel.h
)

target_sources(Stasis PRIVATE
    src/platform/macos/GlobalHotkey_mac.mm
    src/platform/macos/ScreenCapture_mac.mm
    src/platform/macos/Windowing_mac.mm
)

qt_add_resources(Stasis resources
    PREFIX /
    BASE resources
    FILES
        resources/icons/arrow-tapered.svg
        resources/icons/arrow.svg
        resources/icons/close.svg
        resources/icons/copy.svg
        resources/icons/line-wavy.svg
        resources/icons/line.svg
        resources/icons/save.svg
        resources/icons/tray.svg
)

target_include_directories(Stasis PRIVATE src)
target_compile_options(Stasis PRIVATE
    -Wall -Wextra
    $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>
)
target_link_libraries(Stasis PRIVATE
    Qt6::Widgets
    "-framework AppKit"
    "-framework Carbon"
    "-framework CoreGraphics"
    "-framework ScreenCaptureKit"
)

set_target_properties(Stasis PROPERTIES
    OUTPUT_NAME Stasis
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/cmake/macos/Info.plist.in"
    MACOSX_BUNDLE_GUI_IDENTIFIER "${STASIS_BUNDLE_ID}"
    MACOSX_BUNDLE_BUNDLE_NAME Stasis
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
)

# 屏幕录制权限按代码签名识别应用，签名身份不变，重新构建后权限才会保留。
add_custom_command(TARGET Stasis POST_BUILD
    COMMAND codesign --force --sign "${STASIS_CODESIGN_IDENTITY}"
            --identifier "${STASIS_BUNDLE_ID}" "$<TARGET_BUNDLE_DIR:Stasis>"
    VERBATIM
)
