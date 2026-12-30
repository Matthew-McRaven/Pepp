file(GLOB_RECURSE srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.cpp")

pepp_add_embedded_blob(
  test-binutils-regular-a
  INPUT "${CMAKE_CURRENT_LIST_DIR}/data/ar-mixed-members/regular.a"
  SYMBOL test_binutils_regular_a)
pepp_add_embedded_blob(
  test-binutils-thin-a
  INPUT "${CMAKE_CURRENT_LIST_DIR}/data/ar-mixed-members/thin.a"
  SYMBOL test_binutils_thin_a)
set(gcc_rv32_blobs)
foreach(level O0 O1 O2)
  foreach(extension s o)
    set(blob test-binutils-gcc-rv32-${level}-${extension})
    pepp_add_embedded_blob(
      ${blob}
      INPUT "${CMAKE_CURRENT_LIST_DIR}/data/gcc-rv32/program.${level}.${extension}"
      SYMBOL test_binutils_gcc_rv32_${level}_${extension})
    list(APPEND gcc_rv32_blobs ${blob})
  endforeach()
endforeach()

add_executable(test-binutils ${srcs})
target_link_libraries(
  test-binutils PRIVATE pepp-core catch-main test-binutils-regular-a
                        test-binutils-thin-a ${gcc_rv32_blobs})
set_target_properties(test-binutils PROPERTIES FOLDER "qtc_runnable")

if(NOT IOS)
  add_test(NAME test-binutils COMMAND test-binutils
                                      ${PEPP_TESTS_SKIP_THROWS_ARGS})
endif()

pepp_add_run_tests(binutils)

find_program(QEMU_RISCV32 qemu-riscv32)
if(NOT QEMU_RISCV32)
  set(disable_qemu_tests DISABLED)
endif()
pepp_add_run_tests(
  binutils EXTENSION .qemu ${disable_qemu_tests} RUNNER_ARGS --redirect
  qemu-riscv32 "${PROJECT_SOURCE_DIR}/test/run_qemu.py")
