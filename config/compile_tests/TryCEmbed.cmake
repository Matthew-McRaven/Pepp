try_compile(
  PEPP_HAS_C_EMBED
  SOURCES "${CMAKE_CURRENT_LIST_DIR}/c_embed.c"
  CMAKE_FLAGS "-DCMAKE_C_STANDARD=23" "-DCMAKE_C_STANDARD_REQUIRED=OFF")
if(PEPP_HAS_C_EMBED)
  message(STATUS "C compiler supports #embed")
else()
  message(STATUS "C compiler does not support #embed")
endif()
