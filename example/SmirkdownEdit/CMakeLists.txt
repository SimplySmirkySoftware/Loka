cmake_minimum_required(VERSION 3.15)
project(LokaSmirkdownEdit LANGUAGES CXX)

if(APPLE)
  enable_language(OBJCXX)
  loka_suppress_arclite_link()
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
