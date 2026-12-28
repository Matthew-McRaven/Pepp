file(GLOB srcs CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.cpp")

# Tests of the Pep/10 instruction selector, kept out of test-core so that ctest
# can run their files in parallel. Most assemble and simulate one program for
# each seed.
add_executable(verify-pep10-codegen ${srcs})
target_link_libraries(verify-pep10-codegen PRIVATE pepp-core catch-main)
target_include_directories(verify-pep10-codegen PRIVATE ../core/support)
set_target_properties(verify-pep10-codegen PROPERTIES FOLDER "qtc_runnable")

# One ctest entry per source file. Use the filename stem rather than a shard
# count to provide more meaningful output in ctest. A stem matching no tests
# exits 2 rather than silently passing.
if(NOT IOS)
  foreach(src IN LISTS srcs)
    get_filename_component(stem "${src}" NAME_WE)
    add_test(NAME verify-pep10-codegen-${stem}
             COMMAND verify-pep10-codegen --filenames-as-tags "[#${stem}]"
                     ${PEPP_TESTS_SKIP_THROWS_ARGS})
  endforeach()

  # branch.cpp takes the longest, so make ctest start it early.
  set_tests_properties(verify-pep10-codegen-branch PROPERTIES COST 4)
endif()
