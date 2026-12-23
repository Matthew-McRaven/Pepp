# Adds one test per .d file under the calling directory, run by run_dump_test.py. For
# example, ar/read/list.d in test/binutils becomes binutils-ar/read/list.
function(pepp_add_run_tests prefix)
  if(IOS OR EMSCRIPTEN OR NOT Python_FOUND OR NOT TARGET pepp-term)
    return()
  endif()
  set(_dir "${CMAKE_CURRENT_SOURCE_DIR}")
  if(ARGC GREATER 1)
    set(_dir "${ARGV1}")
  endif()
  file(GLOB_RECURSE tests CONFIGURE_DEPENDS "${_dir}/*.d")
  foreach(test IN LISTS tests)
    file(RELATIVE_PATH name "${CMAKE_CURRENT_SOURCE_DIR}" "${test}")
    string(REGEX REPLACE "\\.d$" "" name "${prefix}-${name}")
    add_test(NAME "${name}"
             COMMAND ${Python_EXECUTABLE} -I
                     "${PROJECT_SOURCE_DIR}/test/run_dump_test.py" "${test}")
    set_tests_properties("${name}" PROPERTIES ENVIRONMENT
                                              "PEPP_TERM=$<TARGET_FILE:pepp-term>")
  endforeach()
endfunction()

add_subdirectory(core)
add_subdirectory(binutils)
add_subdirectory(term)
add_subdirectory(verify-pep10-codegen)

if(PEPP_BUILD_GUI)
  add_subdirectory(riscv)
  add_subdirectory(svgdom)
  add_subdirectory(pepp-lib)
  add_subdirectory(verify-isa3)
  add_subdirectory(verify-asmb)
endif()

# Individual tests of that library are responsible for providing their own include guards.
add_subdirectory(3rd)
# After 3rd, since the corpus programs link against the C samples' runtime.
add_subdirectory(corpus)
