# 代码约定和覆盖检查用到 Xcode 的工具，检查的是同一份代码，只在 macOS 上运行。
if(APPLE)
    add_test(NAME lint COMMAND "${CMAKE_SOURCE_DIR}/scripts/lint.py")
endif()

# e2e.cpp 用 Qt 内部的接口代替系统的浅色和深色外观。
set(QT_NO_PRIVATE_MODULE_WARNING ON)
find_package(Qt6 REQUIRED COMPONENTS GuiPrivate Test)
# 平台接口由 e2e.cpp 实现，头文件里的信号仍然要由 moc 生成。
qt_add_executable(StasisE2E e2e.cpp "${CMAKE_SOURCE_DIR}/src/platform/GlobalHotkey.h")
target_link_libraries(StasisE2E PRIVATE StasisCore Qt6::GuiPrivate Qt6::Test webm ZXing)
# 头文件里的内联函数可能用的是测试程序编译的那一份，也要记录。
# 测试要逐个像素比较图片，不优化时占用的 CPU 时间多一倍，所以 Debug 构建里也优化。
target_compile_options(StasisE2E PRIVATE ${coverage_options} ${optimize})
if(WIN32)
    copy_onnxruntime(StasisE2E)
    # 电话和地址的规则是自己写的，用真正的实现测试。
    target_sources(StasisE2E PRIVATE "${CMAKE_SOURCE_DIR}/src/platform/windows/ContentDetection_win.cpp")
endif()

# 分成几份同时运行，每份单独计时。份数和 CMakePresets.json 里同时运行的数量相同。
set(parts 3)
foreach(part RANGE 1 ${parts})
    set(profile "${CMAKE_CURRENT_BINARY_DIR}/e2e_${part}.profraw")
    list(APPEND profiles "${profile}")
    add_test(NAME e2e_${part} COMMAND StasisE2E --part ${part}/${parts})
    set_tests_properties(e2e_${part} PROPERTIES
        TIMEOUT 120
        ENVIRONMENT "LLVM_PROFILE_FILE=${profile}"
        ENVIRONMENT_MODIFICATION "$<$<PLATFORM_ID:Windows>:PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>>"
        FIXTURES_SETUP profile
    )
endforeach()
if(APPLE)
    add_test(NAME coverage COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/coverage.py"
        --profiles ${profiles}
        --libraries "$<TARGET_FILE:StasisCore>" "$<TARGET_FILE:StasisAnnotation>"
    )
    set_tests_properties(coverage PROPERTIES FIXTURES_REQUIRED profile)
endif()
