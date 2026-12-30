# Adds one test per .d file under the calling directory, run by run_dump_test.py. For
# example, ar/read/list.d in test/binutils becomes binutils-ar/read/list.
#   pepp_add_run_tests(PREFIX [DIRECTORY] [DISABLED] [EXTENSION .d] [RUNNER_ARGS ...])
# Pass EXTENSION to add other files, whose tests keep the extension in their names. CTest lists DISABLED tests as not
# run, without failing.
function(pepp_add_run_tests prefix)
  cmake_parse_arguments(PARSE_ARGV 1 ARG "DISABLED" "EXTENSION" "RUNNER_ARGS")
  if(IOS OR EMSCRIPTEN OR NOT Python_FOUND OR NOT TARGET pepp-term)
    return()
  endif()
  set(_dir "${CMAKE_CURRENT_SOURCE_DIR}")
  if(ARG_UNPARSED_ARGUMENTS)
    set(_dir "${ARG_UNPARSED_ARGUMENTS}")
  endif()
  if(NOT ARG_EXTENSION)
    set(ARG_EXTENSION .d)
  endif()
  file(GLOB_RECURSE tests CONFIGURE_DEPENDS "${_dir}/*${ARG_EXTENSION}")
  foreach(test IN LISTS tests)
    file(RELATIVE_PATH name "${CMAKE_CURRENT_SOURCE_DIR}" "${test}")
    string(REGEX REPLACE "\\.d$" "" name "${prefix}-${name}")
    add_test(NAME "${name}"
             COMMAND ${Python_EXECUTABLE} -I
                     "${PROJECT_SOURCE_DIR}/test/run_dump_test.py"
                     ${ARG_RUNNER_ARGS} "${test}")
    set_tests_properties("${name}" PROPERTIES ENVIRONMENT
                                              "PEPP_TERM=$<TARGET_FILE:pepp-term>")
    if(ARG_DISABLED)
      set_tests_properties("${name}" PROPERTIES DISABLED TRUE)
    endif()
  endforeach()
endfunction()

# Adds one test per .qemu file under the calling directory, disabled if QEMU is missing.
find_program(QEMU_RISCV32 qemu-riscv32)
set(QEMU_RUNNER_ARGS --redirect qemu-riscv32 "${PROJECT_SOURCE_DIR}/test/run_qemu.py")
function(pepp_add_qemu_tests prefix)
  if(NOT QEMU_RISCV32)
    set(disabled DISABLED)
  endif()
  pepp_add_run_tests(
    "${prefix}" EXTENSION .qemu ${disabled} RUNNER_ARGS ${QEMU_RUNNER_ARGS})
endfunction()

add_subdirectory(core)
add_subdirectory(binutils)
add_subdirectory(term)
add_subdirectory(verify-pep10-codegen)
add_subdirectory(verify-isa3/verify-isa3-pep10-core)

if(PEPP_BUILD_GUI)
  add_subdirectory(riscv)
  add_subdirectory(svgdom)
  add_subdirectory(pepp-lib)
  add_subdirectory(verify-isa3)
  add_subdirectory(verify-asmb)
endif()

# Individual tests of that library are responsible for providing their own include guards.
add_subdirectory(3rd)
add_subdirectory(corpus)
