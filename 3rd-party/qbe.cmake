# Omit main.c (CLI driver) and non-RISC-V backends (amd64, arm64).
add_library(
  qbe STATIC
  "${CMAKE_CURRENT_LIST_DIR}/qbe/util.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/parse.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/abi.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/cfg.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/mem.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/ssa.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/alias.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/load.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/copy.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/fold.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/gvn.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/gcm.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/simpl.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/ifopt.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/live.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/spill.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/rega.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/emit.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/all.h"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/ops.h"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/rv64/targ.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/rv64/abi.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/rv64/isel.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/rv64/emit.c"
  "${CMAKE_CURRENT_LIST_DIR}/qbe/rv64/all.h")

set_target_properties(
  qbe
  PROPERTIES C_STANDARD 99
             C_STANDARD_REQUIRED ON
             C_EXTENSIONS OFF
             POSITION_INDEPENDENT_CODE ON)

# Consumers must link qbe PRIVATE so emit() in all.h never collides with Qt's macro.
target_include_directories(qbe PUBLIC "${CMAKE_CURRENT_LIST_DIR}/qbe")
