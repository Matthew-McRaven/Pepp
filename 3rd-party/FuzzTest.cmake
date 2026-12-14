# Avoid pulling in ANTLR tests which are part of FuzzTest
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
# Clone Google FuzzTest during CMake configure step
FetchContent_Declare(
    fuzztest
    GIT_REPOSITORY https://github.com/google/fuzztest.git
    GIT_TAG 2026-06-29
    GIT_SHALLOW TRUE)
# Build only the FuzzTest targets that we actually needs. The LLVM libFuzzer
# adaptors in "all" require user-provided LLVMFuzzer* symbols which fail to
# link.
set(_pepp_shared_libs ${BUILD_SHARED_LIBS})
set(BUILD_SHARED_LIBS OFF)
FetchContent_GetProperties(fuzztest)
if(NOT fuzztest_POPULATED)
    FetchContent_Populate(fuzztest)
    # FuzzTest uses C++17, which causes linker errors with our C++23 code.
    file(READ ${fuzztest_SOURCE_DIR}/CMakeLists.txt _fuzztest_cmake)
    string(REPLACE "set(CMAKE_CXX_STANDARD 17)" "set(CMAKE_CXX_STANDARD 23)"
        _fuzztest_cmake "${_fuzztest_cmake}")
    file(WRITE ${fuzztest_SOURCE_DIR}/CMakeLists.txt "${_fuzztest_cmake}")
    add_subdirectory(${fuzztest_SOURCE_DIR} ${fuzztest_BINARY_DIR}
        EXCLUDE_FROM_ALL)
endif()
set(BUILD_SHARED_LIBS ${_pepp_shared_libs})
set(BUILD_TESTING ON CACHE BOOL "" FORCE)