fuzztest_setup_fuzzing_flags()

# Proves FuzzTest, coverage, ASan, and UBSan work before any lexer is involved.
# Each test must fail, because its seed triggers a planted bug.
add_executable(fuzz_smoke fuzz-smoke.cpp)
target_link_libraries(fuzz_smoke PRIVATE fuzztest::fuzztest_gtest_main)
if(PEPP_FUZZING_MODE)
  target_compile_options(
    fuzz_smoke PRIVATE -fsanitize-coverage=inline-8bit-counters,pc-table,trace-cmp)
endif()
target_compile_options(fuzz_smoke PRIVATE -fno-sanitize-recover=undefined)
target_link_options(fuzz_smoke PRIVATE -fno-sanitize-recover=undefined)

add_executable(fuzz_c_lexer fuzz-c-lexer.cpp)
target_include_directories(fuzz_c_lexer PRIVATE ../../core/support)
target_link_libraries(fuzz_c_lexer PRIVATE pepp-core
  fuzztest::fuzztest_gtest_main)

# Builds one executable per source, replacing hyphens with underscores (e.g., fuzz-pep-lexer.cpp builds
# fuzz_pep_lexer).
foreach(name dwarf-reader pep-lexer pep-parser rv-lexer rv-parser tac-parser)
  string(REPLACE "-" "_" target "fuzz_${name}")
  add_executable(${target} fuzz-${name}.cpp)
  target_include_directories(${target} PRIVATE ../../core/support)
  target_link_libraries(${target} PRIVATE pepp-core
                                          fuzztest::fuzztest_gtest_main)
endforeach()

# In unit-test mode, ctest runs each fuzz test briefly on its seeds and random inputs. The smoke test plants bugs,
# so it passes only when it fails.
# TODO: enable once we have a way convert failing inputs to text / uploading for repro behavior in CI.
#foreach(target fuzz_smoke fuzz_c_lexer fuzz_pep_lexer fuzz_pep_parser fuzz_rv_lexer fuzz_rv_parser)
#  add_test(NAME ${target} COMMAND ${target})
#endforeach()
add_test(NAME fuzz_smoke COMMAND fuzz_smoke)
set_tests_properties(fuzz_smoke PROPERTIES WILL_FAIL TRUE)

# Build and fuzz the targets above with scripts/fuzz, which runs on the host.
