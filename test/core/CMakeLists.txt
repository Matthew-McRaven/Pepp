file(GLOB_RECURSE srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.cpp")

# Not sharded, because individual tests are cheap. Process start time would
# dominate runtime.
add_executable(test-core ${srcs})

# See support/case_files.hpp.
file(
  GLOB_RECURSE _case_files
  CONFIGURE_DEPENDS
  RELATIVE "${CMAKE_CURRENT_LIST_DIR}"
  "${CMAKE_CURRENT_LIST_DIR}/*")
list(FILTER _case_files INCLUDE REGEX "/cases/")
set(_case_inputs "")
foreach(_file IN LISTS _case_files)
  list(APPEND _case_inputs --file "${_file}=${CMAKE_CURRENT_LIST_DIR}/${_file}")
endforeach()
list(TRANSFORM _case_files PREPEND "${CMAKE_CURRENT_LIST_DIR}/")
pepp_embed_archive(test_core_cases INPUTS ${_case_inputs} DEPENDS
                   ${_case_files})

target_link_libraries(test-core PRIVATE pepp-core catch-main
                                        pepp-test_core_cases-data)
target_include_directories(test-core PRIVATE support)
set_target_properties(test-core PROPERTIES FOLDER "qtc_runnable")
pepp_precompile_headers(
  test-core
  PRIVATE
  <vector>
  <array>
  <string>
  <memory>
  <span>
  <cstdint>)

if(NOT IOS)
  # Not built with Qt, so it does not get MODULARIZE'd, and can run directly.
  add_test(NAME test-core COMMAND test-core ${PEPP_TESTS_SKIP_THROWS_ARGS})
endif()
