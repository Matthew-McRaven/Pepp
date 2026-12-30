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
# Adds one test per program that the manifest neither skips nor checks only
# through io fixtures.
set(_manifest "${CMAKE_CURRENT_SOURCE_DIR}/manifest.json")
set_property(
  DIRECTORY
  APPEND
  PROPERTY CMAKE_CONFIGURE_DEPENDS "${_manifest}")
file(READ "${_manifest}" _json)
string(JSON _count LENGTH "${_json}" programs)
math(EXPR _last "${_count} - 1")
# Debug builds are too slow to simulate every program in CI. Must join with a
# semicolon, or debug builds pass an empty argument.
set(_emu "$<$<NOT:$<CONFIG:Debug>>:;--emu>")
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
  string(
    JSON
    _result
    ERROR_VARIABLE
    _no_result
    GET
    "${_json}"
    programs
    ${_index}
    result)
  if(_no_skip AND NOT _no_result)
    add_test(
      NAME "corpus/${_name}"
      COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}" check
              --libraries "${_libraries}"
              "${_name}${_emu}"
      COMMAND_EXPAND_LISTS)
    set_tests_properties(
      "corpus/${_name}"
      PROPERTIES ENVIRONMENT "PEPP_TERM=$<TARGET_FILE:pepp-term>"
                 FIXTURES_REQUIRED corpus-libraries)
  endif()
endforeach()
# Checks -O2 on one of the few programs that it compiles differently from -O1.
add_test(NAME corpus/g723_enc_O2 COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}" check -O 2 g723_enc
                                         --emu --libraries "${_libraries}")
set_tests_properties(corpus/g723_enc_O2 PROPERTIES ENVIRONMENT "PEPP_TERM=$<TARGET_FILE:pepp-term>"
                                                   FIXTURES_REQUIRED corpus-libraries)
# Compares compiler-rt's Pep/10 assembly with its C versions.
add_test(NAME corpus/compiler_rt COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}" mutate)
set_tests_properties(corpus/compiler_rt PROPERTIES ENVIRONMENT "PEPP_TERM=$<TARGET_FILE:pepp-term>")
# count exits with 0 even if a command fails, so require the rows of tac (instructions), tacemu (steps) and --emu.
add_test(NAME corpus/count COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}" count -O 1 collatz --emu)
set_tests_properties(
  corpus/count PROPERTIES ENVIRONMENT "PEPP_TERM=$<TARGET_FILE:pepp-term>"
                          PASS_REGULAR_EXPRESSION "\n  instructions +[0-9].*\n  steps +[0-9].*\n  text_bytes +[1-9].*\
\n  emu_steps +[1-9].*\n  stack_usage +[1-9].*\n  mode_i +[1-9].*\n  mode_n +[0-9]")
add_test(NAME corpus/codegen-passes COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}" count -O 1 collatz
                                             --codegen-passes --emu)
set_tests_properties(
  corpus/codegen-passes PROPERTIES ENVIRONMENT "PEPP_TERM=$<TARGET_FILE:pepp-term>"
                                   PASS_REGULAR_EXPRESSION " lowerswitch +destruct_ssa +simpljmp +place_blocks.*\
\n  emu_steps +[1-9]")
# Run each --opt-bisect=0-N of one program through the backend, which only --emu reaches.
add_test(NAME corpus/each-pass COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}" check collatz -O 1
                                        --each-pass --emu --libraries "${_libraries}")
set_tests_properties(corpus/each-pass PROPERTIES ENVIRONMENT "PEPP_TERM=$<TARGET_FILE:pepp-term>"
                                                 FIXTURES_REQUIRED corpus-libraries)
set(PEPP_TEST_DIR "" CACHE PATH "Checkout of Pepp-Test. If empty, CTest runs no torture tests.")
if(NOT PEPP_TEST_DIR)
  return()
endif()
foreach(_directory gcc.c-torture/execute gcc.c-torture/compile)
  file(GLOB _files CONFIGURE_DEPENDS "${PEPP_TEST_DIR}/${_directory}/*.c")
  if(NOT _files)
    message(FATAL_ERROR "PEPP_TEST_DIR: ${PEPP_TEST_DIR}/${_directory} has no tests")
  endif()
  if(_directory MATCHES "compile$")
    set(_command "torture;-c")
  else()
    set(_command "torture${_emu}")
  endif()
  foreach(_file IN LISTS _files)
    get_filename_component(_name "${_file}" NAME_WLE)
    add_test(
      NAME "${_directory}/${_name}"
      COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}" "${_command}" --libraries "${_libraries}"
              "${_file}"
      COMMAND_EXPAND_LISTS)
    # Skip coverage profiles (3 MB per command) and the leak check (4 ms per sanitized command).
    set_tests_properties(
      "${_directory}/${_name}"
      PROPERTIES ENVIRONMENT
                 "PEPP_TERM=$<TARGET_FILE:pepp-term>;LLVM_PROFILE_FILE=/dev/null;ASAN_OPTIONS=detect_leaks=0"
                 FIXTURES_REQUIRED corpus-libraries
                 LABELS "${_directory}"
                 SKIP_RETURN_CODE 77
                 TIMEOUT 300)
  endforeach()
endforeach()
