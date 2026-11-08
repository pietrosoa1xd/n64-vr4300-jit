cmake_minimum_required(VERSION 3.22.1)
project(n64_vr4300_jit LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(N64_BUILD_INTERPRETER_TESTS "Build portable interpreter tests" ON)

function(n64_configure_target target)
    if(ANDROID)
        target_compile_options(${target} PRIVATE
            -O3 -march=armv8-a -fomit-frame-pointer
            -Wall -Wextra -Wpedantic
        )
    elseif(MSVC)
        target_compile_options(${target} PRIVATE /O2 /W4)
    else()
        target_compile_options(${target} PRIVATE -O2 -Wall -Wextra -Wpedantic)
    endif()
endfunction()

if(ANDROID)
    if(NOT ANDROID_ABI STREQUAL "arm64-v8a")
        message(FATAL_ERROR "This JIT emits AArch64 code and requires ANDROID_ABI=arm64-v8a")
    endif()

    # Phase 1 remains a separate, unchanged executable as a regression reference.
    add_executable(n64_vr4300_jit
        main.cpp
        jit_compiler.cpp
        memory_manager.cpp
    )
    n64_configure_target(n64_vr4300_jit)

    add_executable(n64_phase2_tests
        tests/test_main.cpp
        tests/interpreter_tests.cpp
        tests/jit_tests.cpp
        tests/differential_tests.cpp
        cpu/decoder.cpp
        cpu/interpreter.cpp
        jit/jit_compiler.cpp
        jit/arm64_emitter.cpp
        jit/code_cache.cpp
        memory_manager.cpp
    )
    target_compile_definitions(n64_phase2_tests PRIVATE N64_WITH_JIT_TESTS=1)
    n64_configure_target(n64_phase2_tests)
elseif(N64_BUILD_INTERPRETER_TESTS)
    enable_testing()
    add_executable(n64_phase2_interpreter_tests
        tests/test_main.cpp
        tests/interpreter_tests.cpp
        cpu/decoder.cpp
        cpu/interpreter.cpp
    )
    n64_configure_target(n64_phase2_interpreter_tests)
    add_test(NAME n64_phase2_interpreter_tests COMMAND n64_phase2_interpreter_tests)
endif()
