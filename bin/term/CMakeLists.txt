set(PEPP_TERM_CORE_SOURCES
    main.cpp
    commands/about.cpp
    commands/asm/asm.cpp
    commands/binutils/addr2line.cpp
    commands/binutils/ar.cpp
    commands/binutils/ardump.cpp
    commands/binutils/as.cpp
    commands/binutils/emu.cpp
    commands/binutils/ld.cpp
    commands/binutils/readelf.cpp
    commands/cc.cpp
    commands/cpp.cpp
    commands/dumpbooks.cpp
    commands/dumptex.cpp
    commands/frontend.cpp
    commands/get/fig.cpp
    commands/get/io.cpp
    commands/get/macro.cpp
    commands/il.cpp
    commands/ilemu.cpp
    commands/interactive.cpp
    commands/license.cpp
    commands/link_os.cpp
    commands/ls.cpp
    commands/microasm.cpp
    commands/pass_diff.cpp
    commands/pass_options.cpp
    commands/preprocessor_options.cpp
    commands/repro.cpp
    commands/repro_archive.cpp)

set(PEPP_TERM_GUI_SOURCES
    commands/get-qrc.cpp
    commands/ls-imgfmt.cpp
    commands/ls-qrc.cpp
    commands/microrun.cpp
    commands/run.cpp
    commands/rvemu.cpp
    commands/throughput.cpp)

if(PEPP_BUILD_GUI)
  qt6_add_executable(pepp-term ${PEPP_TERM_CORE_SOURCES}
                               ${PEPP_TERM_GUI_SOURCES})
  target_link_libraries(pepp-term PRIVATE cli Qt6::Core catch pepp-lib)
  target_compile_definitions(pepp-term PRIVATE PEPP_BUILD_GUI)
  if(PEPP_PRECOMPILE_HEADERS)
    target_precompile_headers(pepp-term PRIVATE <QtCore>)
  endif()
else()
  add_executable(pepp-term ${PEPP_TERM_CORE_SOURCES})
  target_link_libraries(pepp-term PRIVATE pepp-core cli catch)
endif()
set_target_properties(pepp-term PROPERTIES FOLDER "qtc_runnable")

if(WIN32)
  install(
    TARGETS pepp-term
    COMPONENT Pepp
    RUNTIME DESTINATION bin
    BUNDLE DESTINATION .)
elseif(APPLE AND PEPP_BUILD_GUI)
  set_target_properties(pepp-term PROPERTIES INSTALL_RPATH
                                             "@executable_path/../Frameworks")
  install(
    TARGETS pepp-term
    COMPONENT Pepp
    BUNDLE DESTINATION pepp.app/Contents/MacOS
    RUNTIME DESTINATION pepp.app/Contents/MacOS)
else()
  install(
    TARGETS pepp-term
    COMPONENT Pepp
    RUNTIME DESTINATION bin)
endif()

option(ENABLE_TERM_TESTS "Enable shell tests of pepp" ON)
if(ENABLE_TERM_TESTS AND PEPP_BUILD_GUI AND NOT (EMSCRIPTEN OR IOS))
  # Needed to find config file.
  qt6_add_executable(
    test-term
    ../test/asmrun.cpp
    ../test/test_main.cpp
    ../test/samples.qrc
    ../test/samples.cpp)
  target_include_directories(test-term PRIVATE ${CMAKE_CURRENT_LIST_DIR}/test)
  target_link_libraries(test-term PRIVATE cli catch Qt6::Core)
  add_dependencies(test-term pepp-lib pepp-libplugin pepp)
  add_test(NAME test-term COMMAND test-term ${PEPP_TESTS_SKIP_THROWS_ARGS})
  set_tests_properties(test-term PROPERTIES COST 12)
endif()

function(add_term_alias alias)
  if(NOT TARGET pepp-term)
    message(
      FATAL_ERROR "add_term_alias(${alias}): target pepp-term does not exist")
  endif()
  set(link_path "${CMAKE_CURRENT_BINARY_DIR}/${alias}")
  message("Alias at: ${link_path}")
  if(WIN32)
    set(path_prefix "./")
    set(alias_install_dir "bin")
  elseif(APPLE AND PEPP_BUILD_GUI)
    set(path_prefix "../MacOS/")
    set(alias_install_dir "pepp.app/Contents/bin")
  else()
    set(path_prefix "")
    set(alias_install_dir "bin")
  endif()
  set(_script "${CMAKE_CURRENT_BINARY_DIR}/install-alias-${alias}.cmake")
  file(
    WRITE "${_script}"
    "
    # Select the directory into which we install; ensure it exists
set(_dir \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${alias_install_dir}\")
file(MAKE_DIRECTORY \"\${_dir}\")
file(REMOVE \"\${_dir}/${alias}\")
file(CREATE_LINK \"${path_prefix}pepp-term\" \"\${_dir}/${alias}\" SYMBOLIC)
")
  install(SCRIPT "${_script}" COMPONENT Pepp)
  # Also place the alias next to pepp-term in the build tree, so it is usable
  # without installing. Windows symlinks need elevation/developer mode, so
  # build-tree aliases are POSIX-only.
  if(NOT
     (WIN32
      OR EMSCRIPTEN
      OR IOS))
    add_custom_command(
      TARGET pepp-term
      POST_BUILD
      COMMAND
        ${CMAKE_COMMAND} ARGS -E create_symlink $<TARGET_FILE_NAME:pepp-term>
        "$<TARGET_FILE_DIR:pepp-term>/${alias}"
      VERBATIM)
  endif()
endfunction()
add_term_alias(readelf)
add_term_alias(addr2line)
add_term_alias(par)
add_term_alias(as)
add_term_alias(pas)
add_term_alias(pld)
add_term_alias(pemu)
add_term_alias(pcc)
