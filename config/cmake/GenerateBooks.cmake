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
endif()
