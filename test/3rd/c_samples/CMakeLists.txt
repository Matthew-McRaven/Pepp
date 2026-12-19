# Require pepp-term and python, which are required as part of the tests
if(NOT TARGET pepp-term
   OR NOT Python_FOUND
   OR IOS
   OR EMSCRIPTEN)
  return()
endif()

# A makefile coordinates building and linking these Pep/10 programs
find_program(MAKE_PROGRAM NAMES make gmake)
if(NOT MAKE_PROGRAM)
  message(STATUS "make not found, so the C sample programs are skipped")
  return()
endif()

set(CSAMPLE_BUILDS "${CMAKE_CURRENT_BINARY_DIR}/programs")
add_custom_target(
  csample-programs ALL
  COMMAND
    "${MAKE_PROGRAM}" -C "${CMAKE_CURRENT_SOURCE_DIR}"
    "PEPP=$<TARGET_FILE:pepp-term>" "BUILD=${CSAMPLE_BUILDS}"
    "RTDIR=${PROJECT_SOURCE_DIR}/core/crt/compiler-rt"
  COMMENT "Building the C sample programs")
add_dependencies(csample-programs pepp-term)

# Register one test per .d file, run against the program the Makefile builds in the same directory.
file(
  GLOB tests
  RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
  CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*/*.d")
foreach(test IN LISTS tests)
  get_filename_component(name "${test}" NAME_WE)
  add_test(
    NAME "csample-${name}"
    COMMAND
      ${Python_EXECUTABLE} -I "${PROJECT_SOURCE_DIR}/test/run_dump_test.py"
      "${CSAMPLE_BUILDS}/${test}")
  set_tests_properties(
    "csample-${name}" PROPERTIES ENVIRONMENT
                                 "PEPP_TERM=$<TARGET_FILE:pepp-term>")
endforeach()
