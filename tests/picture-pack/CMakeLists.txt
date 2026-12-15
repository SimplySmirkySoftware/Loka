if(CMAKE_SYSTEM_NAME MATCHES "^Retro(68|PPC)$")
  set(picture_probe "LokaPicturePack${LOKA_CLASSIC_TARGET_SUFFIX}")
  loka_add_toolbox_test_application(${picture_probe} LokaAppleToolboxCore
    ${CMAKE_SOURCE_DIR}/tests/toolbox/src/PicturePackStandaloneMain.cpp
    ${CMAKE_SOURCE_DIR}/tests/toolbox/PaintDamageSize.r)
  target_include_directories(${picture_probe} PRIVATE ${CMAKE_SOURCE_DIR}/tests/standalone)
  set_property(TARGET ${picture_probe} ${picture_probe}_APPL PROPERTY EXCLUDE_FROM_ALL TRUE)
  loka_add_pictures(${picture_probe} FILES Pictures/probe-a.png probe-b.png PACK PROBE.LRP)
elseif(WIN32)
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
elseif(APPLE)
  set(decoy "${CMAKE_CURRENT_SOURCE_DIR}/modern/decoy/probe-b.png")
  set_source_files_properties("${decoy}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  add_executable(LokaPicturePackMacOS EXCLUDE_FROM_ALL MACOSX_BUNDLE
    ${PROJECT_SOURCE_DIR}/tests/macos/PicturePackPin.mm
    ${PROJECT_SOURCE_DIR}/tests/TestingHooks.cpp
    ${LOKA_MACOS_CORE_SOURCES} ${COMMON_SOURCES}
    "${decoy}")
  loka_configure_scenario_test_bundle(LokaPicturePackMacOS
    "com.cubenoy22.loka.picture-pack" "tests")
  loka_add_pictures(LokaPicturePackMacOS FILES Pictures/probe-a.png probe-b.png PACK PROBE.LRP)
  add_dependencies(LokaTestsMacOS LokaPicturePackMacOS)
  add_test(NAME LokaPicturePackMacOS COMMAND LokaPicturePackMacOS)
  set_tests_properties(LokaPicturePackMacOS PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
endif()
