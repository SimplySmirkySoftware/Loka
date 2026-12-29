cmake_minimum_required(VERSION 3.15)
project(LokaSmirkdownEdit LANGUAGES CXX)

if(APPLE)
  enable_language(OBJCXX)
  loka_suppress_arclite_link()
endif()

if(WIN32)
  include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/LokaWin32VisualStyles.cmake)
  if(NOT TARGET LokaWin32Core)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../win32 ${CMAKE_CURRENT_BINARY_DIR}/win32)
  endif()

  add_executable(LokaSmirkdownEditWin32 WIN32 src/main.cpp)
  loka_enable_warnings(LokaSmirkdownEditWin32)
  loka_enable_win32_visual_styles(LokaSmirkdownEditWin32)
  set_target_properties(LokaSmirkdownEditWin32 PROPERTIES
    CXX_STANDARD 98
    CXX_STANDARD_REQUIRED YES
  )

  target_include_directories(LokaSmirkdownEditWin32 PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../common
    ${CMAKE_CURRENT_SOURCE_DIR}/../../win32/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src
  )

  target_link_libraries(LokaSmirkdownEditWin32 PRIVATE LokaWin32Core)
  if(MSVC)
    target_compile_options(LokaSmirkdownEditWin32 PRIVATE /utf-8)
  endif()
endif()

if(APPLE)
  set(MACOS_SOURCES
    src/MacOSMain.mm
    src/main.cpp
  )
  file(GLOB_RECURSE MACOS_HEADERS src/*.hpp)

  add_executable(LokaSmirkdownEditMacOS MACOSX_BUNDLE ${MACOS_SOURCES} ${MACOS_HEADERS})
  loka_enable_warnings(LokaSmirkdownEditMacOS)
  set_target_properties(LokaSmirkdownEditMacOS PROPERTIES
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.loka.smirkdownedit"
    MACOSX_BUNDLE_BUNDLE_NAME "SmirkdownEdit"
    CXX_STANDARD 98
    CXX_STANDARD_REQUIRED YES
    OBJCXX_STANDARD 98
    OBJCXX_STANDARD_REQUIRED YES
  )

  target_include_directories(LokaSmirkdownEditMacOS PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../common
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../../apple/macos/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../../apple/macos/src/context
  )

  target_compile_options(LokaSmirkdownEditMacOS PRIVATE -fno-exceptions -fno-rtti)
  target_link_libraries(LokaSmirkdownEditMacOS PRIVATE LokaMacOSCore)
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND LOKA_MACOS_EXPLICIT_NO_ARC_FLAGS)
    target_compile_options(LokaSmirkdownEditMacOS PRIVATE "-fno-objc-arc")
  endif()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "RetroPPC")
  add_application(LokaSmirkdownEditPPC src/main.cpp Size.r)
  loka_enable_warnings(LokaSmirkdownEditPPC)

  target_include_directories(LokaSmirkdownEditPPC PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../common
  )

  loka_toolbox_unicode(LokaSmirkdownEditPPC)

  target_compile_definitions(LokaSmirkdownEditPPC PRIVATE LOKA_RETRO68=1)

  set_target_properties(LokaSmirkdownEditPPC PROPERTIES
    CXX_STANDARD 98
    CXX_STANDARD_REQUIRED YES
  )

  target_compile_options(LokaSmirkdownEditPPC PRIVATE
    -Os
    -ffunction-sections
    -fdata-sections
    -fno-exceptions
    -fno-rtti
  )
  target_link_options(LokaSmirkdownEditPPC PRIVATE
    -Wl,--gc-sections
  )
endif()
