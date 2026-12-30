pepp_add_run_tests(term "${CMAKE_CURRENT_SOURCE_DIR}/asm")
pepp_add_run_tests(term "${CMAKE_CURRENT_SOURCE_DIR}/cc")
if(TEST term-cc/live-values)
  # Fail if register allocation becomes slow for many live values over many statements.
  set_tests_properties(term-cc/live-values PROPERTIES TIMEOUT 60)
endif()
pepp_add_run_tests(term "${CMAKE_CURRENT_SOURCE_DIR}/cli")
pepp_add_run_tests(term "${CMAKE_CURRENT_SOURCE_DIR}/cpp")
pepp_add_run_tests(term "${CMAKE_CURRENT_SOURCE_DIR}/tac")
pepp_add_qemu_tests(term)
find_program(RISCV_AS NAMES riscv64-unknown-elf-as riscv64-elf-as)
if(NOT QEMU_RISCV32 OR NOT RISCV_AS)
  set(disable_gnu_as_tests DISABLED)
endif()
pepp_add_run_tests(
  term EXTENSION .gnu-as ${disable_gnu_as_tests} RUNNER_ARGS
  --redirect riscv-as "${RISCV_AS}" ${QEMU_RUNNER_ARGS})
# Every write to /dev/full fails. macOS and Windows lack this device.
if(EXISTS "/dev/full")
  pepp_add_run_tests(term "${CMAKE_CURRENT_SOURCE_DIR}/dev-full")
endif()
# Windows cannot limit the size of the files written by a process.
if(UNIX)
  pepp_add_run_tests(term "${CMAKE_CURRENT_SOURCE_DIR}/fsize")
endif()
if(PEPP_BUILD_GUI)
  pepp_add_run_tests(term "${CMAKE_CURRENT_SOURCE_DIR}/samples")
endif()
