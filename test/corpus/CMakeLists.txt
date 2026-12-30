if(IOS
   OR EMSCRIPTEN
   OR NOT Python_FOUND
   OR NOT TARGET pepp-term)
  return()
endif()
set(_libraries "${CMAKE_CURRENT_BINARY_DIR}/libraries")
add_test(NAME corpus/libraries COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}" build-libraries
                                       "${_libraries}")
set_tests_properties(corpus/libraries PROPERTIES ENVIRONMENT "PEPP_TERM=$<TARGET_FILE:pepp-term>"
                                                 FIXTURES_SETUP corpus-libraries)
# Compares compiler-rt's Pep/10 assembly with its C versions.
add_test(NAME corpus/compiler_rt COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}" mutate)
set_tests_properties(corpus/compiler_rt PROPERTIES ENVIRONMENT "PEPP_TERM=$<TARGET_FILE:pepp-term>")
# Debug builds are too slow to simulate every program in CI. Must join with a
# semicolon, or debug builds pass an empty argument.
set(_emulators "$<$<NOT:$<CONFIG:Debug>>:;--emu>")
if(QEMU_RISCV32)
  string(APPEND _emulators ";--qemu")
endif()

function(add_corpus_tests)
  # Pepp's own manifest lists only book figures, and skips them all.
  set(_manifest "${_checkout}/corpus/manifest.json")
  if(NOT EXISTS "${_manifest}")
    message(FATAL_ERROR "${_manifest} is missing. ${_update_checkout}")
  endif()
  set_property(
    DIRECTORY
    APPEND
    PROPERTY CMAKE_CONFIGURE_DEPENDS "${_manifest}")
  file(READ "${_manifest}" _json)
  string(JSON _count LENGTH "${_json}" programs)
  math(EXPR _last "${_count} - 1")
  # Leave out the programs skipped by the manifest.
  foreach(_index RANGE ${_last})
    string(
      JSON
      _name
      GET
      "${_json}"
      programs
      ${_index}
      name)
    string(
      JSON
      _skip
      ERROR_VARIABLE
      _no_skip
      GET
      "${_json}"
      programs
      ${_index}
      skip)
    if(_no_skip)
      add_test(
        NAME "corpus/${_name}"
        COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}" check
                --libraries "${_libraries}"
                "${_name}${_emulators}"
        COMMAND_EXPAND_LISTS)
      set_tests_properties(
        "corpus/${_name}"
        PROPERTIES ENVIRONMENT "${_environment}"
                   FIXTURES_REQUIRED corpus-libraries)
    endif()
  endforeach()
  # Checks -O2 on one of the few programs that it compiles differently from -O1.
  add_test(NAME corpus/g723_enc_O2 COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}" check -O 2 g723_enc
                                           --emu --libraries "${_libraries}")
  set_tests_properties(corpus/g723_enc_O2 PROPERTIES ENVIRONMENT "${_environment}"
                                                     FIXTURES_REQUIRED corpus-libraries)
  # count exits with 0 even if a command fails, so require the rows of tac (instructions), tacemu (steps) and --emu.
  add_test(NAME corpus/count COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}" count -O 1 collatz --emu)
  set_tests_properties(
    corpus/count PROPERTIES ENVIRONMENT "${_environment}"
                            PASS_REGULAR_EXPRESSION "\n  instructions +[0-9].*\n  steps +[0-9].*\n  text_bytes +[1-9].*\
\n  emu_steps +[1-9].*\n  stack_usage +[1-9].*\n  mode_i +[1-9].*\n  mode_n +[0-9]")
  add_test(NAME corpus/codegen-passes COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}" count -O 1 collatz
                                               --codegen-passes --emu)
  set_tests_properties(
    corpus/codegen-passes PROPERTIES ENVIRONMENT "${_environment}"
                                     PASS_REGULAR_EXPRESSION " lowerswitch +destruct_ssa +simpljmp +place_blocks.*\
\n  emu_steps +[1-9]")
  # Run each --opt-bisect=0-N of one program through the backend, which only --emu reaches.
  add_test(NAME corpus/each-pass COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}" check collatz -O 1
                                          --each-pass --emu --libraries "${_libraries}")
  set_tests_properties(corpus/each-pass PROPERTIES ENVIRONMENT "${_environment}"
                                                   FIXTURES_REQUIRED corpus-libraries)
endfunction()

function(add_torture_tests directory)
  file(GLOB _files CONFIGURE_DEPENDS "${_checkout}/${directory}/*.c")
  if(NOT _files)
    message(FATAL_ERROR "${_checkout}/${directory} has no tests. ${_update_checkout}")
  endif()
  if(directory MATCHES "compile$")
    set(_command "torture;-c")
  else()
    set(_command "torture${_emulators}")
  endif()
  foreach(_file IN LISTS _files)
    get_filename_component(_name "${_file}" NAME_WLE)
    add_test(
      NAME "${directory}/${_name}"
      COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}" "${_command}" --libraries "${_libraries}"
              "${_file}"
      COMMAND_EXPAND_LISTS)
    # Skip coverage profiles (3 MB per command) and the leak check (4 ms per sanitized command).
    set_tests_properties(
      "${directory}/${_name}"
      PROPERTIES ENVIRONMENT
                 "PEPP_TERM=$<TARGET_FILE:pepp-term>;LLVM_PROFILE_FILE=/dev/null;ASAN_OPTIONS=detect_leaks=0"
                 FIXTURES_REQUIRED corpus-libraries
                 LABELS "${directory}"
                 SKIP_RETURN_CODE 77
                 TIMEOUT 300)
  endforeach()
endfunction()

set(PEPP_TEST_DIR
    ""
    CACHE PATH "Checkout of Pepp-Test. If empty, CTest uses the submodule test/3rd/pepp-test.")
set(PEPP_TEST_PARTITIONS
    corpus
    CACHE STRING "Corpus and torture tests to register. See test/corpus/README.md.")
set(_checkout "${PEPP_TEST_DIR}")
if(NOT _checkout)
  set(_checkout "${PROJECT_SOURCE_DIR}/test/3rd/pepp-test")
endif()
set(_update_checkout "Run git submodule update --init test/3rd/pepp-test, or update the checkout in PEPP_TEST_DIR.")
# Each build repeats a CONFIGURE_DEPENDS glob, but not EXISTS.
file(GLOB _checked_out CONFIGURE_DEPENDS "${_checkout}/README.md")
if(PEPP_TEST_DIR AND NOT _checked_out)
  message(FATAL_ERROR "PEPP_TEST_DIR: ${_checkout} is not a checkout of Pepp-Test")
endif()
set(_environment "PEPP_TERM=$<TARGET_FILE:pepp-term>;PEPP_TEST_DIR=${_checkout}")
set(_partitions corpus gcc.c-torture/execute gcc.c-torture/compile)
foreach(_partition IN LISTS PEPP_TEST_PARTITIONS)
  if(NOT _partition IN_LIST _partitions)
    message(FATAL_ERROR "PEPP_TEST_PARTITIONS: unknown partition ${_partition}")
  elseif(NOT _checked_out)
    # Register a skipped test, so that ctest reports the missing submodule.
    add_test(NAME "${_partition}/submodule-missing" COMMAND ${CMAKE_COMMAND} -E echo "${_update_checkout}")
    set_tests_properties("${_partition}/submodule-missing" PROPERTIES SKIP_REGULAR_EXPRESSION "git submodule update"
                                                                      LABELS "${_partition}")
  elseif(_partition STREQUAL "corpus")
    add_corpus_tests()
  else()
    add_torture_tests("${_partition}")
  endif()
endforeach()
