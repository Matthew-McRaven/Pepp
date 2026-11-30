file(GLOB_RECURSE srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.cpp")

# Core tests that read data files through Qt's resource system.
qt6_add_executable(test-binutils ${srcs}
                   "${PROJECT_SOURCE_DIR}/config/cmake/main.cpp")
target_link_libraries(test-binutils PRIVATE pepp-core catch Qt6::Core)
set_target_properties(test-binutils PROPERTIES FOLDER "qtc_runnable")

qt_add_resources(
  test-binutils
  "ar_data"
  PREFIX
  "/ar"
  BASE
  "${CMAKE_CURRENT_LIST_DIR}/data/ar-mixed-members"
  FILES
  data/ar-mixed-members/regular.a
  data/ar-mixed-members/thin.a)

if(NOT IOS)
  # WASM execution requires an extra shim script
  if(EMSCRIPTEN)
    add_test(
      NAME test-binutils
      COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} "${PEPP_WASM_TEST_RUNNER}"
              $<TARGET_FILE:test-binutils> ${PEPP_TESTS_SKIP_THROWS_ARGS})
  else()
    add_test(NAME test-binutils COMMAND test-binutils
                                        ${PEPP_TESTS_SKIP_THROWS_ARGS})
  endif()
endif()

pepp_add_run_tests(binutils)
