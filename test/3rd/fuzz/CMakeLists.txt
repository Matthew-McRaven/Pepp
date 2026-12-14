# Clone Google FuzzTest during CMake configure step
FetchContent_Declare(
  fuzztest
  GIT_REPOSITORY https://github.com/google/fuzztest.git
  GIT_TAG main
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

enable_testing()
fuzztest_setup_fuzzing_flags()

# Proves FuzzTest, coverage, and UBSan work before the lexer is involved. It
# must fail by finding its planted bug.
add_executable(fuzz_smoke fuzz-smoke.cpp)
target_link_libraries(fuzz_smoke PRIVATE fuzztest::fuzztest_gtest_main)
target_compile_options(
  fuzz_smoke PRIVATE -fsanitize-coverage=inline-8bit-counters,pc-table,trace-cmp
                     -fno-sanitize-recover=undefined)
target_link_options(fuzz_smoke PRIVATE -fno-sanitize-recover=undefined)

add_executable(fuzz_c_lexer fuzz-c-lexer.cpp)
target_link_libraries(fuzz_c_lexer PRIVATE pepp-core
  fuzztest::fuzztest_gtest_main)
