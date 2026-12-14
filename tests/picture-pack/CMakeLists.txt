# The macOS and Toolbox pins will join this directory in their own PRs.
if(WIN32)
  add_executable(LokaPicturePackWin32 EXCLUDE_FROM_ALL
    ${PROJECT_SOURCE_DIR}/tests/win32/PicturePackPin.cpp)
  target_link_libraries(LokaPicturePackWin32 PRIVATE LokaWin32Core)
  target_include_directories(LokaPicturePackWin32 PRIVATE ${PROJECT_SOURCE_DIR}/win32/src)
  set_target_properties(LokaPicturePackWin32 PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/picture-pack-テスト")
  loka_enable_warnings(LokaPicturePackWin32)
  loka_enable_win32_visual_styles(LokaPicturePackWin32)
  if(MSVC)
    target_compile_options(LokaPicturePackWin32 PRIVATE /utf-8)
  endif()
  loka_add_pictures(LokaPicturePackWin32 FILES Pictures/probe-a.png probe-b.png PACK PROBE.LRP)
  add_custom_command(TARGET LokaPicturePackWin32 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${CMAKE_CURRENT_SOURCE_DIR}/modern/decoy/probe-b.png"
      "$<TARGET_FILE_DIR:LokaPicturePackWin32>"
    VERBATIM)
  add_test(NAME LokaPicturePackWin32 COMMAND LokaPicturePackWin32)
  set_tests_properties(LokaPicturePackWin32 PROPERTIES TIMEOUT 60)
endif()
