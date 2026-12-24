if(IOS
   OR EMSCRIPTEN
   OR NOT Python_FOUND
   OR NOT TARGET pepp-term)
  return()
endif()
# --emu links against the runtime that csample-programs builds, so it needs that
# target.
set(_emu "")
set(_emu_rows "")
set(_check_emu "")
if(TARGET csample-programs)
  set(_emu --emu --runtime
           "${PROJECT_BINARY_DIR}/test/3rd/c_samples/programs")
  set(_emu_rows "\n  text_bytes +[1-9].*\n  emu_steps +[1-9]")
  # Debug builds are too slow to compile and simulate every program in CI, so
  # run the programs only in ilemu. Must start with a semicolon, or debug builds
  # pass an empty argument.
  set(_check_emu "$<$<NOT:$<CONFIG:Debug>>:;${_emu}>")
endif()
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
      COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}/corpus.py"
              check "${_name}${_check_emu}"
      COMMAND_EXPAND_LISTS)
    set_tests_properties(
      "corpus/${_name}" PROPERTIES ENVIRONMENT
                                   "PEPP_TERM=$<TARGET_FILE:pepp-term>")
  endif()
endforeach()
# Checks -O2 on one of the few programs that it compiles differently from -O1.
add_test(NAME corpus/g723_enc_O2 COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}/corpus.py" check -O 2
                                         g723_enc --emu)
set_tests_properties(corpus/g723_enc_O2 PROPERTIES ENVIRONMENT "PEPP_TERM=$<TARGET_FILE:pepp-term>")
# Compares compiler-rt's Pep/10 assembly with its C versions.
add_test(NAME corpus/compiler_rt COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}/mutate.py")
set_tests_properties(corpus/compiler_rt PROPERTIES ENVIRONMENT "PEPP_TERM=$<TARGET_FILE:pepp-term>")
# count exits with 0 even if a command fails, so require cc's instructions row, ilemu's steps row and the rows of --emu.
add_test(NAME corpus/count COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}/corpus.py" count -O 1
                                    collatz --emu)
set_tests_properties(
  corpus/count PROPERTIES ENVIRONMENT "PEPP_TERM=$<TARGET_FILE:pepp-term>"
                          PASS_REGULAR_EXPRESSION "\n  instructions +[0-9].*\n  steps +[0-9].*\n  text_bytes +[1-9].*\
\n  emu_steps +[1-9]")
# Run each --pass-limit of one program through the backend, which only --emu reaches.
add_test(NAME corpus/each-pass COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}/corpus.py" check collatz
                                        -O 1 --each-pass --emu)
set_tests_properties(corpus/each-pass PROPERTIES ENVIRONMENT "PEPP_TERM=$<TARGET_FILE:pepp-term>")
