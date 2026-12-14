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

# Proves FuzzTest, coverage, ASan, and UBSan work before any lexer is involved.
# Each test must fail, because its seed triggers a planted bug.
add_executable(fuzz_smoke fuzz-smoke.cpp)
target_link_libraries(fuzz_smoke PRIVATE fuzztest::fuzztest_gtest_main)
target_compile_options(
  fuzz_smoke PRIVATE -fsanitize-coverage=inline-8bit-counters,pc-table,trace-cmp
                     -fno-sanitize-recover=undefined)
target_link_options(fuzz_smoke PRIVATE -fno-sanitize-recover=undefined)

add_executable(fuzz_c_lexer fuzz-c-lexer.cpp)
target_link_libraries(fuzz_c_lexer PRIVATE pepp-core
  fuzztest::fuzztest_gtest_main)

# Builds one executable per source, replacing hyphens with underscores (e.g., fuzz-pep-lexer.cpp builds
# fuzz_pep_lexer).
foreach(name pep-lexer pep-parser rv-lexer rv-parser)
  string(REPLACE "-" "_" target "fuzz_${name}")
  add_executable(${target} fuzz-${name}.cpp)
  target_link_libraries(${target} PRIVATE pepp-core
                                          fuzztest::fuzztest_gtest_main)
endforeach()

# Run inside the fuzz container (config/docker/fuzz.sh) from /b, after build-fuzz.sh:
#   fuzz-test.py output/fuzz_c_lexer CLexer.LexText --for 30m
#   fuzz-test.py output/fuzz_c_lexer CLexer.LexFragments --for 30m
#   fuzz-test.py output/fuzz_pep_lexer PepLexer.LexesAnyText --for 30m
#   fuzz-test.py output/fuzz_pep_lexer PepLexer.LexesFragments --for 30m
#   fuzz-test.py output/fuzz_pep_parser PepParser.ParsesAnyText --for 30m
#   fuzz-test.py output/fuzz_pep_parser PepParser.ParsesFragments --for 30m
#   fuzz-test.py output/fuzz_pep_parser PepParser.ParsesStructuredPrograms --for 30m
#   fuzz-test.py output/fuzz_rv_lexer RiscvLexer.LexesAnyText --for 30m
#   fuzz-test.py output/fuzz_rv_lexer RiscvLexer.LexesFragments --for 30m
#   fuzz-test.py output/fuzz_rv_parser RiscvParser.ParsesAnyText --for 30m
#   fuzz-test.py output/fuzz_rv_parser RiscvParser.ParsesFragments --for 30m
#   fuzz-test.py output/fuzz_rv_parser RiscvParser.ParsesStructuredPrograms --for 30m
# Each run saves crashing inputs under repro/ and replays and minimizes them.
#
# To get the source text of a failure, replay its (minimized) reproducer. The
# fuzzer prints the reproducer path, e.g.:
#   Reproducer file was dumped at: repro/min/76101ec5cdfe8671/be02d04231567a0a
# Replaying prints the program between "=== Input ===" and "=== End input ===",
# followed by the sanitizer report:
#   fuzz-test.py output/fuzz_rv_parser RiscvParser.ParsesStructuredPrograms \
#     --replay repro/min/76101ec5cdfe8671/be02d04231567a0a
