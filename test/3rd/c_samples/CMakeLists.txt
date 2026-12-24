pepp_add_run_tests(csample)

# The runtime build needs pepp-term. The corpus tests also need Python.
if(NOT TARGET pepp-term
   OR NOT Python_FOUND
   OR IOS
   OR EMSCRIPTEN)
  return()
endif()

# A Makefile builds the Pep/10 OS and compiler-rt, which the corpus programs link against.
# TODO: remove when corpus.py links with cc.
find_program(MAKE_PROGRAM NAMES make gmake)
if(NOT MAKE_PROGRAM)
  message(STATUS "make not found, so the corpus programs do not run on Pep/10")
  return()
endif()

add_custom_target(
  csample-programs ALL
  COMMAND
    "${MAKE_PROGRAM}" -C "${CMAKE_CURRENT_SOURCE_DIR}"
    "PEPP=$<TARGET_FILE:pepp-term>"
    "BUILD=${CMAKE_CURRENT_BINARY_DIR}/programs"
    "RTDIR=${PROJECT_SOURCE_DIR}/core/crt/compiler-rt" runtime
  COMMENT "Building the Pep/10 runtime for the corpus programs")
add_dependencies(csample-programs pepp-term)
