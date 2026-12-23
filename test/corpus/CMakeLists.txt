if(IOS
   OR EMSCRIPTEN
   OR NOT Python_FOUND
   OR NOT TARGET pepp-term)
  return()
endif()
# --emu links against the runtime that csample-programs builds, so it needs that
# target.
set(_emu "")
if(TARGET csample-programs)
  set(_emu --emu --runtime
           "${PROJECT_BINARY_DIR}/test/3rd/c_samples/programs")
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
              check "${_name}" ${_emu})
    set_tests_properties(
      "corpus/${_name}" PROPERTIES ENVIRONMENT
                                   "PEPP_TERM=$<TARGET_FILE:pepp-term>")
  endif()
endforeach()
# count exits with 0 even if cc or ilemu fails, so require cc's instructions row and ilemu's steps row.
add_test(NAME corpus/count COMMAND ${Python_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}/corpus.py" count -O 1
                                    collatz)
set_tests_properties(
  corpus/count PROPERTIES ENVIRONMENT "PEPP_TERM=$<TARGET_FILE:pepp-term>"
                          PASS_REGULAR_EXPRESSION "\n  instructions +[0-9].*\n  steps +[0-9]")
