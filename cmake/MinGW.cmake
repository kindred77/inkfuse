# MinGW-w64 builds the engine and the C runtime together. JIT DLLs import
# runtime functions from this same DLL, including the thread-local context.
cmake_minimum_required(VERSION 3.20)
if (NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR NOT CMAKE_C_COMPILER_ID STREQUAL "GNU")
    message(FATAL_ERROR "Use 64-bit MinGW-w64 GCC")
endif ()
find_package(Threads REQUIRED)
find_package(gflags CONFIG REQUIRED)
find_path(XXHASH_INCLUDE_DIR xxhash.h)
if (NOT XXHASH_INCLUDE_DIR)
    set(XXHASH_INCLUDE_DIR "${CMAKE_BINARY_DIR}")
    file(DOWNLOAD "https://raw.githubusercontent.com/Cyan4973/xxHash/v0.8.1/xxhash.h"
         "${XXHASH_INCLUDE_DIR}/xxhash.h"
         EXPECTED_HASH SHA256=d4f2b91b547c79061649186721a6b331609f2bf8595485a21ea631c82ec3ef93
         TLS_VERIFY ON)
endif ()

list(REMOVE_ITEM SRC_CC "${CMAKE_SOURCE_DIR}/src/exec/InterruptableJob.cpp")
add_library(inkfuse SHARED ${SRC_CC} ${RUNTIME_SRC_CC} src/exec/InterruptableJobWin.cpp)
target_include_directories(inkfuse PUBLIC src thirdparty PRIVATE "${XXHASH_INCLUDE_DIR}")
target_compile_definitions(inkfuse PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN PRIVATE
    XXH_INLINE_ALL INKFUSE_CC="${CMAKE_C_COMPILER}")
target_link_libraries(inkfuse PUBLIC Threads::Threads)
target_link_options(inkfuse PRIVATE -Wl,--export-all-symbols)
target_precompile_headers(inkfuse PRIVATE <algorithm> <array> <atomic> <cassert> <cstdint>
    <cstring> <functional> <iostream> <limits> <memory> <optional> <sstream> <thread>
    <unordered_map> <unordered_set> <variant> <vector>)
add_executable(inkfuse_runner tools/inkfuse_runner.cpp)
target_link_libraries(inkfuse_runner PRIVATE inkfuse gflags)

set(INKFUSE_LLVM_ROOT "" CACHE PATH "Optional MinGW LLVM 21 prefix")
enable_testing()
add_test(NAME win_runner_smoke
    COMMAND "${CMAKE_COMMAND}" "-DRUNNER=$<TARGET_FILE:inkfuse_runner>"
            "-DLLVM_ROOT=${INKFUSE_LLVM_ROOT}" "-DREPO=${CMAKE_SOURCE_DIR}"
            -P "${CMAKE_SOURCE_DIR}/test/windows_runner.cmake")
set_tests_properties(win_runner_smoke PROPERTIES TIMEOUT 300)

if(INKFUSE_LLVM_ROOT)
    set(backend src/codegen/backend_llvm/BackendLLVM.cpp)
    target_sources(inkfuse PRIVATE ${backend})
    set_source_files_properties(${backend} PROPERTIES SKIP_PRECOMPILE_HEADERS ON
        INCLUDE_DIRECTORIES "${INKFUSE_LLVM_ROOT}/include" COMPILE_OPTIONS "-O1;-Wa,-mbig-obj")
    set_source_files_properties(src/exec/PipelineExecutor.cpp PROPERTIES COMPILE_DEFINITIONS INKFUSE_LLVM)
    target_link_libraries(inkfuse PRIVATE "${INKFUSE_LLVM_ROOT}/bin/libLLVM-21.dll")
endif()
