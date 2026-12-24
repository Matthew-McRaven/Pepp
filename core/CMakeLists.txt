# Extract git and build version metadata for pepp-core.
include("${PROJECT_SOURCE_DIR}/config/cmake/git.cmake")
get_git_head_revision(GIT_REFSPEC GIT_SHA1)
git_get_exact_tag(GIT_TAG)
if(GIT_TAG MATCHES ".*NOTFOUND")
  set(GIT_TAG "unknown")
  set(GIT_HAS_TAG 0)
else()
  set(GIT_HAS_TAG 1)
endif()
git_local_changes(GIT_CLEAN_RAW)
if(GIT_CLEAN_RAW MATCHES "CLEAN")
  set(GIT_CLEAN "1")
else()
  set(GIT_CLEAN "0")
endif()
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/core/version_gen.cpp.in"
               "${CMAKE_CURRENT_BINARY_DIR}/version_gen.cpp" @ONLY)

# Build this library statically, because it will be consumed in two different
# SOs The first is the actual pepplib library, and the other is nanobind.
file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.cpp"
     "${CMAKE_CURRENT_LIST_DIR}/*.hpp")
add_library(pepp-core STATIC ${sources}
                             "${CMAKE_CURRENT_BINARY_DIR}/version_gen.cpp")
set_target_properties(pepp-core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(
  pepp-core
  PUBLIC fmt
         spdlog
         cxxgraph
         flat
         kitty
         mockturtle
         elfio
         zpp_bits
         cnl
         rapidxml
         libzstd)
if(PEPP_ENABLE_FUZZING
   AND PEPP_FUZZING_MODE
   AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  # Provide edge feedback for FuzzTest.
  target_compile_options(
    pepp-core
    PRIVATE -fsanitize-coverage=inline-8bit-counters,pc-table,trace-cmp)
endif()
target_include_directories(pepp-core PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(pepp-core PRIVATE pepp-books-data pepp-about-data
                                        pepp-crt-data)

if(PEPP_PRECOMPILE_HEADERS)
  # Precompile elements of the standard library.
  pepp_precompile_headers(
    pepp-core
    PRIVATE
    <string>
    <memory>
    <vector>
    <map>
    <optional>
    <algorithm>
    <stdexcept>
    <array>)
  # Precompile most expensive headers from this library.
  pepp_precompile_headers(
    pepp-core PRIVATE "${CMAKE_CURRENT_LIST_DIR}/core/math/geom/interval.hpp")
endif()
