file(GLOB_RECURSE srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.cpp")

pepp_add_embedded_blob(
  test-binutils-regular-a
  INPUT "${CMAKE_CURRENT_LIST_DIR}/data/ar-mixed-members/regular.a"
  SYMBOL test_binutils_regular_a)
pepp_add_embedded_blob(
  test-binutils-thin-a
  INPUT "${CMAKE_CURRENT_LIST_DIR}/data/ar-mixed-members/thin.a"
  SYMBOL test_binutils_thin_a)

add_executable(test-binutils ${srcs})
target_link_libraries(
  test-binutils PRIVATE pepp-core catch-main test-binutils-regular-a
                        test-binutils-thin-a)
set_target_properties(test-binutils PROPERTIES FOLDER "qtc_runnable")

if(NOT IOS)
  add_test(NAME test-binutils COMMAND test-binutils
                                      ${PEPP_TESTS_SKIP_THROWS_ARGS})
endif()

pepp_add_run_tests(binutils)
