add_test(NAME lint COMMAND "${CMAKE_SOURCE_DIR}/scripts/lint.py")

find_package(Qt6 REQUIRED COMPONENTS Test)
# 平台接口由 e2e.cpp 实现，头文件里的信号仍然要由 moc 生成。
qt_add_executable(StasisE2E e2e.cpp "${CMAKE_SOURCE_DIR}/src/platform/GlobalHotkey.h")
target_link_libraries(StasisE2E PRIVATE StasisCore Qt6::Test webm)
# 头文件里的内联函数可能用的是测试程序编译的那一份，也要记录。
target_compile_options(StasisE2E PRIVATE ${coverage_options})

set(profile "${CMAKE_CURRENT_BINARY_DIR}/e2e.profraw")
add_test(NAME e2e COMMAND StasisE2E)
set_tests_properties(e2e PROPERTIES
    TIMEOUT 120
    ENVIRONMENT "LLVM_PROFILE_FILE=${profile}"
    FIXTURES_SETUP profile
)
add_test(NAME coverage COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/coverage.py"
    "${profile}" "$<TARGET_FILE:StasisCore>" "$<TARGET_FILE:StasisAnnotation>"
)
set_tests_properties(coverage PROPERTIES FIXTURES_REQUIRED profile)
