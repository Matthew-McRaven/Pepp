# Embed a binary file into a standalone C11 static library exposing
# <symbol>_data and <symbol>_size.
function(pepp_add_embedded_blob target)
  set(_one_value INPUT SYMBOL)
  set(_multi_value DEPENDS)
  cmake_parse_arguments(ARG "" "${_one_value}" "${_multi_value}" ${ARGN})

  if(NOT Python_FOUND)
    message(
      FATAL_ERROR "pepp_add_embedded_blob(${target}) requires Python >= 3.12.")
  endif()
  if(NOT ARG_INPUT OR NOT ARG_SYMBOL)
    message(
      FATAL_ERROR
        "pepp_add_embedded_blob(${target}): INPUT and SYMBOL are required.")
  endif()

  set(_script "${PROJECT_SOURCE_DIR}/scripts/embed_blob.py")
  set(_gen_c "${CMAKE_CURRENT_BINARY_DIR}/${target}.c")
  add_custom_command(
    OUTPUT "${_gen_c}"
    COMMAND "${Python_EXECUTABLE}" "${_script}" --input "${ARG_INPUT}" --output
            "${_gen_c}" --symbol "${ARG_SYMBOL}"
    DEPENDS "${_script}" "${ARG_INPUT}" ${ARG_DEPENDS}
    COMMENT "Embedding ${ARG_INPUT} into ${target}"
    VERBATIM)

  set_source_files_properties("${_gen_c}" PROPERTIES SKIP_PRECOMPILE_HEADERS ON
                                                     SKIP_LINTING ON)

  add_library(${target} STATIC "${_gen_c}")
  set_target_properties(
    ${target}
    PROPERTIES POSITION_INDEPENDENT_CODE ON
               C_STANDARD 11
               C_STANDARD_REQUIRED ON
               SKIP_PRECOMPILE_HEADERS ON
               C_CLANG_TIDY ""
               CXX_CLANG_TIDY "")
endfunction()

if(Python_FOUND AND EXISTS "${PROJECT_DATA_DIR}/books")
  set(PEPP_BOOKS_TAR "${CMAKE_BINARY_DIR}/books.tar")
  set(_pepp_book_dirs
      "${PROJECT_DATA_DIR}/books/cs4e" "${PROJECT_DATA_DIR}/books/cs5e"
      "${PROJECT_DATA_DIR}/books/cs6e")
  file(GLOB_RECURSE _pepp_book_files CONFIGURE_DEPENDS
       "${PROJECT_DATA_DIR}/books/cs4e/*" "${PROJECT_DATA_DIR}/books/cs5e/*"
       "${PROJECT_DATA_DIR}/books/cs6e/*")
  set(_pepp_pack_books "${PROJECT_SOURCE_DIR}/scripts/pack_books.py")

  add_custom_command(
    OUTPUT "${PEPP_BOOKS_TAR}"
    COMMAND "${Python_EXECUTABLE}" "${_pepp_pack_books}" --output
            "${PEPP_BOOKS_TAR}" ${_pepp_book_dirs}
    DEPENDS "${_pepp_pack_books}" ${_pepp_book_files}
    COMMENT "Packing books into TAR archive"
    VERBATIM)

  add_custom_target(pepp-books-tar ALL DEPENDS "${PEPP_BOOKS_TAR}")

  set(PEPP_BOOKS_TAR_ZST "${CMAKE_BINARY_DIR}/books.tar.zst")
  if(CMAKE_CROSSCOMPILING OR NOT TARGET zstd)
    find_program(_pepp_zstd zstd REQUIRED)
    set(_pepp_zstd_depends "${PEPP_BOOKS_TAR}")
  else()
    set(_pepp_zstd zstd)
    set(_pepp_zstd_depends "${PEPP_BOOKS_TAR}" zstd)
  endif()

  add_custom_command(
    OUTPUT "${PEPP_BOOKS_TAR_ZST}"
    COMMAND "${_pepp_zstd}" -22 -k -f -q -o "${PEPP_BOOKS_TAR_ZST}"
            "${PEPP_BOOKS_TAR}"
    DEPENDS ${_pepp_zstd_depends}
    COMMENT "Compressing books TAR archive with zstd"
    VERBATIM)

  add_custom_target(pepp-books-tar-zst ALL DEPENDS "${PEPP_BOOKS_TAR_ZST}")

  pepp_add_embedded_blob(
    pepp-books-data
    INPUT
    "${PEPP_BOOKS_TAR_ZST}"
    SYMBOL
    pepp_books_tar_zst
    DEPENDS
    pepp-books-tar-zst)
endif()
