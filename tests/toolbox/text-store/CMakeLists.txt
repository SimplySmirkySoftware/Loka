add_application(LokaToolboxTextStore main.cpp Controller.cpp Native.cpp ViewProbe.cpp Allocation.cpp ../unicode-lifecycle/Size.r)
loka_toolbox_unicode(LokaToolboxTextStore)
target_include_directories(LokaToolboxTextStore PRIVATE
  ${CMAKE_SOURCE_DIR}/apple/toolbox/src
  ${CMAKE_SOURCE_DIR}/tests)
loka_enable_warnings(LokaToolboxTextStore)
set_target_properties(LokaToolboxTextStore PROPERTIES
  CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
target_compile_options(LokaToolboxTextStore PRIVATE -fno-rtti)
target_compile_definitions(LokaToolboxTextStore PRIVATE LOKA_RETRO68=1)
