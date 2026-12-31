# 代码约定和覆盖检查用到 Xcode 的工具，检查的是同一份代码，只在 macOS 上运行。
if(APPLE)
    add_test(NAME lint COMMAND "${CMAKE_SOURCE_DIR}/scripts/lint.py")
    add_test(NAME bundle COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/bundle.py" "$<TARGET_BUNDLE_DIR:Stasis>")
endif()

# support/Fakes.h 用 Qt 内部的接口代替系统的浅色和深色外观。
set(QT_NO_PRIVATE_MODULE_WARNING ON)
find_package(Qt6 REQUIRED COMPONENTS GuiPrivate Test)
# e2e 里每个文件是一个同名的测试类，新增的文件会自动加入。support 是它们共用的部分。
file(GLOB test_sources CONFIGURE_DEPENDS e2e/*.cpp)
file(GLOB support_sources CONFIGURE_DEPENDS support/*.cpp support/*.h)
# moc 只在扫描过的文件或 CMake 文件变化时重新运行，只新增一个文件时两者都不变。
# 把文件清单登记为 CMake 文件，清单变化时 moc 也会重新运行。
set(source_list "${CMAKE_CURRENT_BINARY_DIR}/sources.txt")
file(CONFIGURE OUTPUT "${source_list}" CONTENT "${test_sources};${support_sources}" @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source_list}")
# 平台接口由 support/Fakes.cpp 实现，头文件里的信号仍然要由 moc 生成。
qt_add_executable(StasisE2E ${test_sources} ${support_sources} "${CMAKE_SOURCE_DIR}/src/platform/GlobalHotkey.h"
    "${CMAKE_SOURCE_DIR}/src/app/Application.cpp" "${CMAKE_SOURCE_DIR}/src/app/Application.h")
# 只翻译了一部分的语言，和 translations/ 里的放在一起。
qt_add_resources(StasisE2E test_translations PREFIX / BASE support FILES support/translations/zh-SG.json)
# 测试用的公钥，代替 resources/update-key.pub。私钥由 support/Fakes.cpp 生成。
qt_add_resources(StasisE2E test_update_key PREFIX / BASE support FILES support/update-key.pub)
# Stasis 只编译了校验签名的部分，测试还要签名。名字加上另外的前缀，和程序里的分开。
add_library(mldsa_signing STATIC "${mldsa_SOURCE_DIR}/mldsa/mldsa_native.c")
target_compile_definitions(mldsa_signing PUBLIC
    MLD_CONFIG_PARAMETER_SET=65 MLD_CONFIG_NAMESPACE_PREFIX=signing MLD_CONFIG_NO_RANDOMIZED_API)
target_include_directories(mldsa_signing SYSTEM PUBLIC "${mldsa_SOURCE_DIR}/mldsa")
set_target_properties(mldsa_signing PROPERTIES AUTOMOC OFF COMPILE_WARNING_AS_ERROR OFF)
target_include_directories(StasisE2E PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
# 每个测试类都引用它，里面的 Qt 头文件只解析一次。
target_precompile_headers(StasisE2E PRIVATE support/Fixture.h)
target_link_libraries(StasisE2E PRIVATE StasisCore Qt6::GuiPrivate Qt6::Test mldsa_signing webm ZXing)
# 头文件里的内联函数可能用的是测试程序编译的那一份，也要记录。
# 测试要逐个像素比较图片，不优化时占用的 CPU 时间多一倍，所以 Debug 构建里也优化。
target_compile_options(StasisE2E PRIVATE ${coverage_options} ${optimize})
if(WIN32)
    copy_onnxruntime(StasisE2E)
    # 电话和地址的规则是自己写的，用真正的实现测试。
    target_sources(StasisE2E PRIVATE "${CMAKE_SOURCE_DIR}/src/platform/windows/ContentDetection_win.cpp")
endif()

# 每个测试类单独运行和计时，同时运行几个由 CMakePresets.json 决定。
set(profiles "${CMAKE_CURRENT_BINARY_DIR}/profiles")
foreach(source ${test_sources})
    cmake_path(GET source STEM test)
    add_test(NAME e2e_${test} COMMAND StasisE2E ${test})
    set_tests_properties(e2e_${test} PROPERTIES
        TIMEOUT 120
        # 识别文字时会启动另外的进程，%p 是进程的编号，每个进程各写一份。
        ENVIRONMENT "LLVM_PROFILE_FILE=${profiles}/${test}-%p.profraw"
        ENVIRONMENT_MODIFICATION "$<$<PLATFORM_ID:Windows>:PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>>"
        FIXTURES_REQUIRED empty_profiles
        FIXTURES_SETUP profile
    )
endforeach()
if(APPLE)
    # 每次的文件名都不同，先删掉上一次的，否则会算上旧的记录。
    add_test(NAME empty_profiles COMMAND "${CMAKE_COMMAND}" -E rm -rf "${profiles}")
    set_tests_properties(empty_profiles PROPERTIES FIXTURES_SETUP empty_profiles)
    add_test(NAME coverage COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/coverage.py"
        --profiles "${profiles}"
        --libraries "$<TARGET_FILE:StasisCore>" "$<TARGET_FILE:StasisAnnotation>"
    )
    set_tests_properties(coverage PROPERTIES FIXTURES_REQUIRED profile)
endif()
