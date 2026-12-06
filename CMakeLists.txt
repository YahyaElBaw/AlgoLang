cmake_minimum_required(VERSION 3.20)
file(STRINGS "${CMAKE_SOURCE_DIR}/VERSION" ALGO_VERSION_RAW LIMIT_COUNT 1)
string(STRIP "${ALGO_VERSION_RAW}" ALGO_VERSION)
project(algo VERSION ${ALGO_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

include(FetchContent)
FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(JSON_BuildTests OFF CACHE INTERNAL "")
set(JSON_Install OFF CACHE INTERNAL "")
FetchContent_MakeAvailable(nlohmann_json)

if(WIN32)
    enable_language(RC)
endif()

# Point CMake at LLVM with -DLLVM_DIR=/path/to/lib/cmake/llvm if it is not found.
find_package(LLVM REQUIRED CONFIG)
message(STATUS "LLVM ${LLVM_PACKAGE_VERSION} (${LLVM_DIR})")
if(LLVM_VERSION_MAJOR LESS 18)
    message(FATAL_ERROR "Algo needs LLVM 18 or newer")
endif()

# Runtime library linked into every compiled Algo program (and into algoc for --run JIT)
add_library(algort STATIC runtime/algo_rt.c)
set_target_properties(algort PROPERTIES
    PREFIX "lib"
    OUTPUT_NAME "algort"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)
target_include_directories(algort PUBLIC "${CMAKE_SOURCE_DIR}/runtime")

# Reusable LLVM-free compiler front end (for driver, unit tests, and LSP)
add_library(algo_frontend STATIC
    src/Diag.cpp src/AST.cpp src/Lexer.cpp
    src/Parser.cpp src/Sema.cpp src/Frontend.cpp)
target_include_directories(algo_frontend PUBLIC "${CMAKE_SOURCE_DIR}/src")

# LSP 3.17 JSON-RPC layer (depends only on algo_frontend + nlohmann_json)
add_library(algo_lsp STATIC src/lsp/Analysis.cpp src/lsp/Server.cpp)
target_include_directories(algo_lsp PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(algo_lsp PUBLIC algo_frontend nlohmann_json::nlohmann_json)

# Pure C++17 AST simulator (shared between native tests and WebAssembly)
add_library(algo_sim STATIC src/sim/Interpreter.cpp)
target_include_directories(algo_sim PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(algo_sim PUBLIC algo_frontend)

# The compiler
add_executable(algoc src/main.cpp src/CodeGen.cpp)

target_include_directories(algoc PRIVATE ${LLVM_INCLUDE_DIRS})
separate_arguments(LLVM_DEFS NATIVE_COMMAND ${LLVM_DEFINITIONS})
target_compile_definitions(algoc PRIVATE ${LLVM_DEFS} ALGO_RUNTIME_LIB="$<TARGET_FILE:algort>")
target_link_libraries(algoc PRIVATE algo_lsp algo_frontend algort)
if(MINGW)
    target_link_options(algoc PRIVATE -Wl,--stack,16777216)
endif()

if(LLVM_LINK_LLVM_DYLIB)
    target_link_libraries(algoc PRIVATE LLVM) # one shared libLLVM (Debian/Ubuntu, Homebrew, MSYS2)
else()
    llvm_map_components_to_libnames(LLVM_LIBS core support passes target orcjit
        ${LLVM_NATIVE_ARCH}codegen ${LLVM_NATIVE_ARCH}asmparser ${LLVM_NATIVE_ARCH}info)
    target_link_libraries(algoc PRIVATE ${LLVM_LIBS})
endif()

# Standalone user-facing launcher (`algo run file.algo`, `algo build`, `algo ir`)
add_executable(algo src/algo_cli.cpp)
if(MINGW)
    target_link_options(algo PRIVATE -static -static-libgcc -static-libstdc++)
endif()

if(WIN32)
    target_sources(algoc PRIVATE src/algo.rc)
    target_sources(algo PRIVATE src/algo.rc)
endif()

include(GNUInstallDirs)
install(TARGETS algoc algo RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(TARGETS algort ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
install(FILES icons/algo.ico DESTINATION "${CMAKE_INSTALL_DATADIR}/icons")

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/unit_tests.cpp")
    enable_testing()
    add_executable(algo_unit_tests tests/unit_tests.cpp)
    target_link_libraries(algo_unit_tests PRIVATE algo_lsp algo_sim algo_frontend)
    add_test(NAME algo-unit-tests COMMAND algo_unit_tests)
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_lsp.py")
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        enable_testing()
        add_test(NAME algo-lsp-tests
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_lsp.py" "$<TARGET_FILE:algo>")
    endif()
endif()

if(EXISTS "${CMAKE_SOURCE_DIR}/tests/run_tests.sh")
    enable_testing()
    if(WIN32)
        find_program(SH_EXECUTABLE sh HINTS "C:/msys64/usr/bin" "C:/Program Files/Git/usr/bin")
        if(SH_EXECUTABLE)
            add_test(NAME algo-tests
                COMMAND "${SH_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/run_tests.sh" "$<TARGET_FILE:algoc>"
                WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/tests")
            if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_check.sh")
                add_test(NAME algo-check-tests
                    COMMAND "${SH_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_check.sh" "$<TARGET_FILE:algo>"
                    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/tests")
            endif()
        else()
            message(WARNING "No POSIX shell 'sh' found; skipping ctest registration for run_tests.sh")
        endif()
    else()
        add_test(NAME algo-tests
            COMMAND sh "${CMAKE_SOURCE_DIR}/tests/run_tests.sh" "$<TARGET_FILE:algoc>"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/tests")
        if(EXISTS "${CMAKE_SOURCE_DIR}/tests/test_check.sh")
            add_test(NAME algo-check-tests
                COMMAND sh "${CMAKE_SOURCE_DIR}/tests/test_check.sh" "$<TARGET_FILE:algo>"
                WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/tests")
        endif()
    endif()
endif()
