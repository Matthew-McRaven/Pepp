# Omit main.c (CLI driver) and codegen.c (x86-64 emitter).
add_library(
  slimcc STATIC
  "${CMAKE_CURRENT_LIST_DIR}/slimcc/alloc.c"
  "${CMAKE_CURRENT_LIST_DIR}/slimcc/bitint.c"
  "${CMAKE_CURRENT_LIST_DIR}/slimcc/hashmap.c"
  "${CMAKE_CURRENT_LIST_DIR}/slimcc/parse.c"
  "${CMAKE_CURRENT_LIST_DIR}/slimcc/preprocess.c"
  "${CMAKE_CURRENT_LIST_DIR}/slimcc/strings.c"
  "${CMAKE_CURRENT_LIST_DIR}/slimcc/tokenize.c"
  "${CMAKE_CURRENT_LIST_DIR}/slimcc/type.c"
  "${CMAKE_CURRENT_LIST_DIR}/slimcc/unicode.c"
  "${CMAKE_CURRENT_LIST_DIR}/slimcc/slimcc.h")

set_target_properties(
  slimcc
  PROPERTIES C_STANDARD 11
             C_STANDARD_REQUIRED ON
             C_EXTENSIONS OFF
             POSITION_INDEPENDENT_CODE ON)

# Clang warns on #pragma STDC FENV_ACCESS ON, and Emscripten lacks floating-point exceptions.
target_compile_definitions(slimcc PRIVATE BOOTSTRAP_NO_FENV)

if(SANITIZE AND CMAKE_C_COMPILER_ID MATCHES "Clang")
  # BUFF_CAST reads unaligned bytes, and eval_fp_int_cast converts out-of-range floats.
  target_compile_options(slimcc PRIVATE -fno-sanitize=alignment,float-cast-overflow)
endif()

# Consumers must link slimcc PRIVATE so its POSIX headers do not leak transitively.
target_include_directories(slimcc PUBLIC "${CMAKE_CURRENT_LIST_DIR}/slimcc")
