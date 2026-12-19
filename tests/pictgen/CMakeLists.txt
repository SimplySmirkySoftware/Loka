add_executable(PictGenTests Main.cpp Fixtures.cpp Pixels.cpp Refusals.cpp
  ../../apple/toolbox/src/PictParser.cpp ../../apple/toolbox/src/ToolboxPictAdmission.cpp)
target_include_directories(PictGenTests PRIVATE ../../apple/toolbox/src)
set_target_properties(PictGenTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS OFF)
target_compile_options(PictGenTests PRIVATE -fno-exceptions)
loka_enable_warnings(PictGenTests)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # GCC 15 at -O3 reports -Wstringop-overflow and -Warray-bounds inside
  # libstdc++'s std::vector insert and resize for these fixtures (linux-release
  # CI; GCC 13 and 14 are silent). Test target only; the tool keeps every warning.
  target_compile_options(PictGenTests PRIVATE -Wno-stringop-overflow -Wno-array-bounds)
endif()
add_dependencies(PictGenTests LokaPictGen)
foreach(case Pixels Pack Refusals Limits FileBudget Largest Publication Rig)
  set(work "${CMAKE_CURRENT_BINARY_DIR}/${case}")
  file(MAKE_DIRECTORY "${work}")
  add_test(NAME testPictGen${case} COMMAND PictGenTests $<TARGET_FILE:LokaPictGen> ${case})
  set_tests_properties(testPictGen${case} PROPERTIES WORKING_DIRECTORY "${work}")
endforeach()

file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/FieldGuide")
add_test(NAME testPictGenFieldGuide COMMAND PictGenTests $<TARGET_FILE:LokaPictGen> FieldGuide
  "${PROJECT_SOURCE_DIR}/example/DocumentPage/assets/map.png")
set_tests_properties(testPictGenFieldGuide PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/FieldGuide")
