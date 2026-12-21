# Embed a binary file (or empty blob when INPUT is omitted) into a static C library exposing <symbol>_data and <symbol>_size.
function(pepp_add_embedded_blob target)
  set(_one_value INPUT SYMBOL)
  set(_multi_value DEPENDS)
  cmake_parse_arguments(ARG "" "${_one_value}" "${_multi_value}" ${ARGN})

  if(NOT ARG_SYMBOL)
    message(FATAL_ERROR "pepp_add_embedded_blob(${target}): SYMBOL is required.")
  endif()

  set(_script "${PROJECT_SOURCE_DIR}/scripts/embed_blob.py")
  set(_gen_c "${CMAKE_CURRENT_BINARY_DIR}/${target}.c")
  set(_input_args "")
  set(_depends "${_script}" ${ARG_DEPENDS})
  if(ARG_INPUT)
    list(APPEND _input_args --input "${ARG_INPUT}")
    list(APPEND _depends "${ARG_INPUT}")
  endif()
  if(PEPP_HAS_C_EMBED)
    list(APPEND _input_args --use-embed)
    set(_c_standard 23)
    set(_c_standard_required OFF)
  else()
    set(_c_standard 11)
    set(_c_standard_required ON)
  endif()

  add_custom_command(
    OUTPUT "${_gen_c}"
    COMMAND "${Python_EXECUTABLE}" "${_script}" ${_input_args} --output
            "${_gen_c}" --symbol "${ARG_SYMBOL}"
    DEPENDS ${_depends}
    COMMENT "Embedding resource into ${target}"
    VERBATIM)

  set_source_files_properties(
    "${_gen_c}" PROPERTIES SKIP_PRECOMPILE_HEADERS ON SKIP_LINTING ON)
  if(ARG_INPUT)
    set_source_files_properties("${_gen_c}"
                                PROPERTIES OBJECT_DEPENDS "${ARG_INPUT}")
  endif()

  add_library(${target} STATIC "${_gen_c}")
  set_target_properties(
    ${target}
    PROPERTIES POSITION_INDEPENDENT_CODE ON
               C_STANDARD ${_c_standard}
               C_STANDARD_REQUIRED ${_c_standard_required}
               SKIP_PRECOMPILE_HEADERS ON
               C_CLANG_TIDY ""
               CXX_CLANG_TIDY "")
endfunction()

# Compress a TAR archive at zstd level 19 and embed it into a C11 static library.
function(pepp_embed_compressed_tar target)
  set(_one_value TAR ZST SYMBOL ZST_TARGET)
  cmake_parse_arguments(ARG "" "${_one_value}" "" ${ARGN})

  if(CMAKE_CROSSCOMPILING OR NOT TARGET zstd)
    find_program(_pepp_zstd zstd REQUIRED)
    set(_pepp_zstd_depends "${ARG_TAR}")
  else()
    set(_pepp_zstd zstd)
    set(_pepp_zstd_depends "${ARG_TAR}" zstd)
  endif()

  add_custom_command(
    OUTPUT "${ARG_ZST}"
    COMMAND "${_pepp_zstd}" -19 -k -f -q -o "${ARG_ZST}" "${ARG_TAR}"
    DEPENDS ${_pepp_zstd_depends}
    COMMENT "Compressing ${ARG_TAR} with zstd"
    VERBATIM)

  add_custom_target(${ARG_ZST_TARGET} ALL DEPENDS "${ARG_ZST}")
  pepp_add_embedded_blob(
    ${target}
    INPUT "${ARG_ZST}"
    SYMBOL "${ARG_SYMBOL}"
    DEPENDS ${ARG_ZST_TARGET})
endfunction()

set(_pepp_pack_archive "${PROJECT_SOURCE_DIR}/scripts/pack_archive.py")

if(EXISTS "${PROJECT_DATA_DIR}/books")
  set(PEPP_BOOKS_TAR "${CMAKE_BINARY_DIR}/books.tar")
  set(_pepp_book_dirs
      "${PROJECT_DATA_DIR}/books/cs4e"
      "${PROJECT_DATA_DIR}/books/cs5e"
      "${PROJECT_DATA_DIR}/books/cs6e")
  file(
    GLOB_RECURSE _pepp_book_files CONFIGURE_DEPENDS
    "${PROJECT_DATA_DIR}/books/cs4e/*"
    "${PROJECT_DATA_DIR}/books/cs5e/*"
    "${PROJECT_DATA_DIR}/books/cs6e/*")

  add_custom_command(
    OUTPUT "${PEPP_BOOKS_TAR}"
    COMMAND "${Python_EXECUTABLE}" "${_pepp_pack_archive}" --output
            "${PEPP_BOOKS_TAR}" ${_pepp_book_dirs}
    DEPENDS "${_pepp_pack_archive}" ${_pepp_book_files}
    COMMENT "Packing books into TAR archive"
    VERBATIM)

  add_custom_target(pepp-books-tar ALL DEPENDS "${PEPP_BOOKS_TAR}")

  set(PEPP_BOOKS_TAR_ZST "${CMAKE_BINARY_DIR}/books.tar.zst")
  pepp_embed_compressed_tar(
    pepp-books-data
    TAR "${PEPP_BOOKS_TAR}"
    ZST "${PEPP_BOOKS_TAR_ZST}"
    ZST_TARGET pepp-books-tar-zst
    SYMBOL pepp_books_tar_zst)
else()
  pepp_add_embedded_blob(pepp-books-data SYMBOL pepp_books_tar_zst)
endif()

if(EXISTS "${PROJECT_DATA_DIR}/about")
  set(PEPP_ABOUT_TAR "${CMAKE_BINARY_DIR}/about.tar")
  file(GLOB_RECURSE _pepp_about_files CONFIGURE_DEPENDS
       "${PROJECT_DATA_DIR}/about/*")

  add_custom_command(
    OUTPUT "${PEPP_ABOUT_TAR}"
    COMMAND
      "${Python_EXECUTABLE}" "${_pepp_pack_archive}" --output "${PEPP_ABOUT_TAR}"
      --file "about/LICENSE_FULL=${PROJECT_SOURCE_DIR}/LICENSE"
      --file "about/LICENSE_NOTICE=${PROJECT_SOURCE_DIR}/NOTICE"
      "${PROJECT_DATA_DIR}/about"
    DEPENDS "${_pepp_pack_archive}"
            "${PROJECT_SOURCE_DIR}/LICENSE"
            "${PROJECT_SOURCE_DIR}/NOTICE"
            ${_pepp_about_files}
    COMMENT "Packing about and license data into TAR archive"
    VERBATIM)

  add_custom_target(pepp-about-tar ALL DEPENDS "${PEPP_ABOUT_TAR}")

  set(PEPP_ABOUT_TAR_ZST "${CMAKE_BINARY_DIR}/about.tar.zst")
  pepp_embed_compressed_tar(
    pepp-about-data
    TAR "${PEPP_ABOUT_TAR}"
    ZST "${PEPP_ABOUT_TAR_ZST}"
    ZST_TARGET pepp-about-tar-zst
    SYMBOL pepp_about_tar_zst)
else()
  pepp_add_embedded_blob(pepp-about-data SYMBOL pepp_about_tar_zst)
endif()
