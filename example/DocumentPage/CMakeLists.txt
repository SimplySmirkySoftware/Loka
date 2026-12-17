if(APPLE)
  enable_language(OBJCXX)
  loka_suppress_arclite_link()

  add_executable(LokaFieldGuideMacOS MACOSX_BUNDLE MacOSMain.mm)
  set_target_properties(LokaFieldGuideMacOS PROPERTIES
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.loka.fieldguide"
    MACOSX_BUNDLE_BUNDLE_NAME "LokaFieldGuideMacOS"
    CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES
    OBJCXX_STANDARD 98 OBJCXX_STANDARD_REQUIRED YES)
  target_link_libraries(LokaFieldGuideMacOS PRIVATE LokaMacOSCore)
  if(CMAKE_OBJCXX_COMPILER_ID MATCHES "Clang" AND LOKA_MACOS_EXPLICIT_NO_ARC_FLAGS)
    target_compile_options(LokaFieldGuideMacOS PRIVATE -fno-objc-arc)
  endif()
  loka_enable_warnings(LokaFieldGuideMacOS)
  loka_add_pictures(LokaFieldGuideMacOS FILES map.png)
elseif(WIN32)
  include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/LokaWin32VisualStyles.cmake)

  add_executable(LokaFieldGuideWin32 WIN32 Win32Main.cpp)
  set_target_properties(LokaFieldGuideWin32 PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  target_link_libraries(LokaFieldGuideWin32 PRIVATE LokaWin32Core)
  loka_enable_warnings(LokaFieldGuideWin32)
  loka_enable_win32_visual_styles(LokaFieldGuideWin32)
  if(MSVC)
    target_compile_options(LokaFieldGuideWin32 PRIVATE /utf-8)
  endif()
  loka_add_pictures(LokaFieldGuideWin32 FILES map.png)
endif()
