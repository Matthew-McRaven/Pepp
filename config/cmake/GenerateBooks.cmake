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

# Pack files into a TAR archive, compress it at zstd level 19, and embed it into the static library pepp-<name>-data.
# Pass INPUTS to scripts/pack_archive.py as arguments.
function(pepp_embed_archive name)
  cmake_parse_arguments(ARG "" "" "INPUTS;DEPENDS" ${ARGN})

  set(_pack_archive "${PROJECT_SOURCE_DIR}/scripts/pack_archive.py")
  set(_tar "${CMAKE_BINARY_DIR}/${name}.tar")
  add_custom_command(
    OUTPUT "${_tar}"
    COMMAND "${Python_EXECUTABLE}" "${_pack_archive}" --output "${_tar}"
            ${ARG_INPUTS}
    DEPENDS "${_pack_archive}" ${ARG_DEPENDS}
    COMMENT "Packing ${name} into TAR archive"
    VERBATIM)
  add_custom_target(pepp-${name}-tar ALL DEPENDS "${_tar}")

  if(CMAKE_CROSSCOMPILING OR NOT TARGET zstd)
    find_program(_pepp_zstd zstd REQUIRED)
    set(_pepp_zstd_depends "${_tar}")
  else()
    set(_pepp_zstd zstd)
    set(_pepp_zstd_depends "${_tar}" zstd)
  endif()

  set(_zst "${_tar}.zst")
  add_custom_command(
    OUTPUT "${_zst}"
    COMMAND "${_pepp_zstd}" -19 -k -f -q -o "${_zst}" "${_tar}"
    DEPENDS ${_pepp_zstd_depends}
    COMMENT "Compressing ${_tar} with zstd"
    VERBATIM)
  add_custom_target(pepp-${name}-tar-zst ALL DEPENDS "${_zst}")

  pepp_add_embedded_blob(
    pepp-${name}-data
    INPUT "${_zst}"
    SYMBOL pepp_${name}_tar_zst
    DEPENDS pepp-${name}-tar-zst)
endfunction()

if(EXISTS "${PROJECT_DATA_DIR}/books")
  set(_pepp_book_dirs
      "${PROJECT_DATA_DIR}/books/cs4e"
      "${PROJECT_DATA_DIR}/books/cs5e"
      "${PROJECT_DATA_DIR}/books/cs6e")
  file(
    GLOB_RECURSE _pepp_book_files CONFIGURE_DEPENDS
    "${PROJECT_DATA_DIR}/books/cs4e/*"
    "${PROJECT_DATA_DIR}/books/cs5e/*"
    "${PROJECT_DATA_DIR}/books/cs6e/*")
  pepp_embed_archive(books INPUTS ${_pepp_book_dirs} DEPENDS
                     ${_pepp_book_files})
else()
  pepp_add_embedded_blob(pepp-books-data SYMBOL pepp_books_tar_zst)
endif()

if(EXISTS "${PROJECT_DATA_DIR}/about")
  file(GLOB_RECURSE _pepp_about_files CONFIGURE_DEPENDS
       "${PROJECT_DATA_DIR}/about/*")
  pepp_embed_archive(
    about
    INPUTS
    --file
    "about/LICENSE_FULL=${PROJECT_SOURCE_DIR}/LICENSE"
    --file
    "about/LICENSE_NOTICE=${PROJECT_SOURCE_DIR}/NOTICE"
    "${PROJECT_DATA_DIR}/about"
    DEPENDS
    "${PROJECT_SOURCE_DIR}/LICENSE"
    "${PROJECT_SOURCE_DIR}/NOTICE"
    ${_pepp_about_files})
else()
  pepp_add_embedded_blob(pepp-about-data SYMBOL pepp_about_tar_zst)
endif()

# The C runtime ships as source, since Pepp compiles it for each target.
file(GLOB_RECURSE _pepp_crt_files CONFIGURE_DEPENDS
     "${PROJECT_SOURCE_DIR}/core/crt/*")
pepp_embed_archive(
  crt
  INPUTS
  --file
  "COPYING.RUNTIME=${PROJECT_SOURCE_DIR}/core/crt/COPYING.RUNTIME"
  "${PROJECT_SOURCE_DIR}/core/crt/builtin"
  "${PROJECT_SOURCE_DIR}/core/crt/compiler-rt"
  "${PROJECT_SOURCE_DIR}/core/crt/libc"
  "${PROJECT_SOURCE_DIR}/core/crt/pep10"
  "${PROJECT_SOURCE_DIR}/core/crt/riscv"
  DEPENDS
  ${_pepp_crt_files})
