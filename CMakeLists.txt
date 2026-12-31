cmake_minimum_required(VERSION 3.15)

include(cmake/LokaWebApp.cmake)
_loka_web_project_mode(LOKA_WEB_SUBPROJECT)
if(LOKA_WEB_SUBPROJECT AND NOT CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
  message(FATAL_ERROR "Only the Web rail supports use as a subproject today")
endif()
project(Loka VERSION 0.0.8 LANGUAGES CXX)
include(cmake/LokaWarnings.cmake)
include(cmake/LokaPictures.cmake)
if(LOKA_WEB_SUBPROJECT)
  add_subdirectory(web)
  return()
endif()

option(LOKA_ENABLE_APPLE "Enable Apple platform targets" ON)
option(LOKA_BUILD_SMIRKYCARD "Build the optional QuickJS Scene-switching experiment" OFF)
option(LOKA_MACOS_EXPLICIT_NO_ARC_FLAGS "Add explicit -fno-objc-arc flags to macOS example targets" ON)
option(LOKA_MACOS_SUPPRESS_ARCLITE_LINK "Remove libarclite from generated macOS link settings" OFF)
option(TEST_BUILD "Enable test build mode" OFF)
option(LOKA_COMPILE_PINS "Register compile-refusal tests (Linux CI gate)" OFF)
option(LOKA_SMIRKDOWN_EDIT "Build the SmirkdownEdit document editor example" OFF)
option(LOKA_FIELD_GUIDE "Build the field guide document example, which needs lrpc (and LokaPictGen on Classic)" OFF)
option(LOKA_PICTURE_PINS "Register the picture-pack pins, which need the host tools (lrpc, LokaPictGen)" OFF)
option(LOKA_MAME_SCENARIOS "Register the MAME-backed scenario tests" OFF)
option(LOKA_WIN32_SCENARIOS "Register the rig-local Win32 scenario tests" OFF)
option(LOKA_ENABLE_STANDALONE_TARGETS
  "Register the finite Flow and autonomous Loop application targets" OFF)
option(LOKA_LIFECYCLE_AUDIT "Enable lifecycle alive-counter auditing" OFF)
option(LOKA_RETRO68_DIAGNOSTICS
  "Diagnostic Retro68 profile: keep MacsBug names, the function-tick profiler, and debug-stats dumps" OFF)
set(LOKA_SCRAPBOOK_R_HEADER_DIR
  "${PROJECT_SOURCE_DIR}/example/ScrapbookUI/src" CACHE PATH
  "Directory containing lrpc's generated ScrapbookUI R.hpp")
option(LOKA_TOOLBOX_MULTIVERSAL_INTERFACES
  "Build Toolbox targets against Retro68's redistributable Multiversal Interfaces" OFF)

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/LokaStandalonePerformance.cmake)

macro(loka_suppress_arclite_link)
  if(LOKA_MACOS_SUPPRESS_ARCLITE_LINK)
    foreach(_loka_implicit_link_var
        CMAKE_CXX_IMPLICIT_LINK_LIBRARIES
        CMAKE_OBJCXX_IMPLICIT_LINK_LIBRARIES)
      if(DEFINED ${_loka_implicit_link_var})
        list(FILTER ${_loka_implicit_link_var} EXCLUDE REGEX ".*arclite.*")
      endif()
    endforeach()
  endif()
endmacro()

set(LOKA_CLASSIC_MAC OFF)
if(CMAKE_SYSTEM_NAME MATCHES "^Retro(68|PPC|Carbon)$")
  set(LOKA_CLASSIC_MAC ON)
endif()

set(LOKA_MACOS OFF)
if(APPLE AND CMAKE_SYSTEM_NAME STREQUAL "Darwin")
  set(LOKA_MACOS ON)
  # CMake looks up its default bundle template through CMAKE_MODULE_PATH.
  # Keep Retina capability explicit for old-SDK builds and future app bundles.
  list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake/macos")
endif()

# Compact vs diagnostic Classic profile (#135). Compact (the default) ships
# without the function-tick profiler and without the debug-stats dump chain;
# the diagnostic profile keeps both plus MacsBug names. add_definitions so
# the macros stay uniform across LokaAppleToolboxCore and the app targets
# (PROFILE_FUNC expands inside shared headers).
if(LOKA_CLASSIC_MAC AND LOKA_RETRO68_DIAGNOSTICS)
  add_definitions(-DLOKA_RETRO68_DIAGNOSTICS=1 -DLOKA_PROFILE_FUNC_TICKS=1)
endif()

set(LOKA_CLASSIC_TARGET_SUFFIX "")
if(CMAKE_SYSTEM_NAME STREQUAL "Retro68")
  set(LOKA_CLASSIC_TARGET_SUFFIX "68K")
elseif(CMAKE_SYSTEM_NAME MATCHES "^Retro(PPC|Carbon)$")
  set(LOKA_CLASSIC_TARGET_SUFFIX "PPC")
endif()

# Size.r files keep the 68K partitions (#1103) apart from the PPC ones (#1109)
# through this generated Rez include.
if(LOKA_CLASSIC_MAC)
  set(LOKA_CLASSIC_68K 0)
  if(CMAKE_SYSTEM_NAME STREQUAL "Retro68")
    set(LOKA_CLASSIC_68K 1)
  endif()
  configure_file(cmake/LokaClassicTarget.r.in "${CMAKE_BINARY_DIR}/rez/LokaClassicTarget.r" @ONLY)
  list(APPEND REZ_INCLUDE_PATH "${CMAKE_BINARY_DIR}/rez")
endif()

if(TEST_BUILD)
  add_definitions(-DTEST_BUILD -DLOKA_DIAG=1)
endif()

if(LOKA_LIFECYCLE_AUDIT)
  add_definitions(-DLOKA_LIFECYCLE_AUDIT)
endif()

# Top-level CTest wiring so `ctest --test-dir <build dir>` finds test targets
# registered in subdirectories (e.g. LokaTestsMacOS) as well as the headless
# suite below. include(CTest) rather than enable_testing() so ctest's
# DartConfiguration.tcl exists (VS Code invokes ctest with -T test). The
# property suppresses the CDash dashboard targets (Nightly/Continuous/...)
# that would otherwise clutter generated Xcode/MSVC projects.
set_property(GLOBAL PROPERTY CTEST_TARGETS_ADDED 1)
include(CTest)

if(NOT WIN32 AND NOT LOKA_CLASSIC_MAC)
  add_test(NAME scriptClassicReleaseDisks
    COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/ClassicReleaseDisksTest.py)
  add_test(NAME scriptMameDevDisk
    COMMAND bash ${PROJECT_SOURCE_DIR}/tests/scripts/MameDevDiskTest.sh)
  add_test(NAME scriptMameBootDisk
    COMMAND bash ${PROJECT_SOURCE_DIR}/tests/scripts/MameBootDiskTest.sh)
endif()

foreach(_loka_invalid_performance_runs IN ITEMS abc ON 0 2 11)
  add_test(NAME "standalonePerformanceConfigRejects-${_loka_invalid_performance_runs}"
    COMMAND ${CMAKE_COMMAND}
      -DLOKA_REPOSITORY_ROOT=${CMAKE_CURRENT_SOURCE_DIR}
      -DLOKA_TEST_PERFORMANCE_RUNS=${_loka_invalid_performance_runs}
      -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/StandalonePerformanceConfigProbe.cmake)
  set_tests_properties(
    "standalonePerformanceConfigRejects-${_loka_invalid_performance_runs}"
    PROPERTIES WILL_FAIL TRUE)
endforeach()
unset(_loka_invalid_performance_runs)
add_test(NAME standalonePerformanceConfigAccepts-3
  COMMAND ${CMAKE_COMMAND}
    -DLOKA_REPOSITORY_ROOT=${CMAKE_CURRENT_SOURCE_DIR}
    -DLOKA_TEST_PERFORMANCE_RUNS=3
    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/StandalonePerformanceConfigProbe.cmake)

# The SmirkyCard disk-script ASCII wall, one case per refusal shape: an
# embedded NUL followed by an em-dash (a text read stops at the NUL), a bare
# em-dash, a control byte, DEL, and a "00" that straddles two allowed bytes.
foreach(_loka_ascii_case IN ITEMS
    "clean|6f6b09746162200d0a|-1"
    "nulThenEmDash|61626300646566e2809478|3"
    "emDash|616263e2809478|3"
    "control|610162|1"
    "del|617f|1"
    "straddledZeroes|200a300a|-1")
  string(REPLACE "|" ";" _loka_ascii_fields "${_loka_ascii_case}")
  list(GET _loka_ascii_fields 0 _loka_ascii_name)
  list(GET _loka_ascii_fields 1 _loka_ascii_hex)
  list(GET _loka_ascii_fields 2 _loka_ascii_offset)
  add_test(NAME "smirkyCardDiskScriptAscii-${_loka_ascii_name}"
    COMMAND ${CMAKE_COMMAND}
      -DLOKA_REPOSITORY_ROOT=${CMAKE_CURRENT_SOURCE_DIR}
      -DHEX=${_loka_ascii_hex}
      -DEXPECT_OFFSET=${_loka_ascii_offset}
      -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts/SmirkyCardDiskScriptAsciiProbe.cmake)
endforeach()
unset(_loka_ascii_case)
unset(_loka_ascii_fields)
unset(_loka_ascii_name)
unset(_loka_ascii_hex)
unset(_loka_ascii_offset)

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/LokaTestSources.cmake)

# Compile-only regression pins are built by the headless test profile and by
# the Classic diagnostic profile, but are never linked into shipped binaries.
if(TEST_BUILD OR (LOKA_CLASSIC_MAC AND LOKA_RETRO68_DIAGNOSTICS))
  add_library(LokaProfilerCompileTest OBJECT
    ${PROJECT_SOURCE_DIR}/tests/ProfilerCompileTest.cpp
  )
  loka_enable_warnings(LokaProfilerCompileTest)
  target_include_directories(LokaProfilerCompileTest PRIVATE
    ${PROJECT_SOURCE_DIR}/common
  )
  target_compile_definitions(LokaProfilerCompileTest PRIVATE
    LOKA_PROFILE_FUNC_TICKS=1
  )
  set_target_properties(LokaProfilerCompileTest PROPERTIES
    CXX_STANDARD 98
    CXX_STANDARD_REQUIRED YES
  )
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Emscripten")
  add_subdirectory(web)
  if(TEST_BUILD)
    add_subdirectory(tests/web/FileAssets)
  endif()
  option(LOKA_WEB_PICTURE_FIXTURE "Build the packed document picture browser fixture" OFF)
  if(LOKA_WEB_PICTURE_FIXTURE)
    add_subdirectory(tests/web/PackedPictures)
  endif()
  add_subdirectory(example/HelloWorld)
  add_subdirectory(example/MineSweeper)
  add_subdirectory(example/Tutorial)
  # The native field guide gate below runs after this Web-only early return.
  if(LOKA_FIELD_GUIDE)
    add_subdirectory(example/DocumentPage)
  endif()
  loka_finalize_web_apps()
  loka_verify_warning_floor()
  return()
endif()

if(WIN32)
  add_subdirectory(win32)
endif()

if(APPLE AND LOKA_ENABLE_APPLE)
  add_subdirectory(apple)
endif()

if(LOKA_CLASSIC_MAC)
  add_subdirectory(apple/common/carbon)
  add_subdirectory(apple/toolbox)
endif()

if(LOKA_SMIRKDOWN_EDIT AND ((CMAKE_SYSTEM_NAME STREQUAL "RetroPPC" AND TARGET LokaAppleToolboxUnicodeCore) OR
    (NOT CMAKE_CROSSCOMPILING AND (WIN32 OR (LOKA_MACOS AND LOKA_ENABLE_APPLE)))))
  add_subdirectory(example/SmirkdownEdit)
endif()

# Web registers the field guide before catalog finalization above.
if(LOKA_FIELD_GUIDE AND (CMAKE_SYSTEM_NAME MATCHES "^Retro(68|PPC)$" OR
    (NOT CMAKE_CROSSCOMPILING AND (WIN32 OR (LOKA_MACOS AND LOKA_ENABLE_APPLE)))))
  add_subdirectory(example/DocumentPage)
endif()

if(WIN32 OR (LOKA_MACOS AND LOKA_ENABLE_APPLE) OR LOKA_CLASSIC_MAC)
add_subdirectory(example/HelloWorld)
add_subdirectory(example/MineSweeper)
add_subdirectory(example/SimpleViewer)
add_subdirectory(example/SimpleText)
add_subdirectory(example/ScrapbookUI)
add_subdirectory(example/FloppyBird)
add_subdirectory(example/SmirkBench)
add_subdirectory(example/LazyList)
add_subdirectory(example/Tutorial)
add_subdirectory(example/CardShowcase)

if(WIN32 AND TARGET LokaStandaloneLoopWin32All)
  add_dependencies(LokaStandaloneLoopWin32All LokaSimpleViewerWin32 LokaSimpleTextWin32)
  if(TARGET LokaFieldGuideWin32)
    add_dependencies(LokaStandaloneLoopWin32All LokaFieldGuideWin32)
  endif()
endif()
if(APPLE AND TARGET LokaStandaloneLoopMacOSAll)
  add_dependencies(LokaStandaloneLoopMacOSAll LokaSimpleViewerMacOS)
endif()
endif()

if(NOT IOS)
  add_subdirectory(tests/toolbox)
endif()

# Shared compile environment for contract tests and their compile-only twins.
add_library(LokaContractTestEnvironment INTERFACE)
target_include_directories(LokaContractTestEnvironment INTERFACE
  ${LOKA_SCRAPBOOK_R_HEADER_DIR}
  ${PROJECT_SOURCE_DIR}/tests
  ${PROJECT_SOURCE_DIR}/tools
  ${PROJECT_SOURCE_DIR}/common
)
target_compile_definitions(LokaContractTestEnvironment INTERFACE TEST_BUILD)

if(TEST_BUILD)
  add_subdirectory(tests/compile)
endif()

# Linux/WSL headless tests.
if(NOT WIN32 AND NOT APPLE AND NOT LOKA_CLASSIC_MAC)
  file(GLOB_RECURSE LOKA_COMMON_SOURCES CONFIGURE_DEPENDS
    ${PROJECT_SOURCE_DIR}/common/*.cpp
  )

  # The shipping compile. Every Linux target above defines TEST_BUILD, so the
  # branches that only exist without it -- MenuBarDefinition::clone()'s
  # failure-injection gate, the TEST_ID paths -- were never compiled on this
  # platform at all. This object library compiles common/ the way a shipped
  # binary sees it, under the same warnings-as-errors floor. The standalone
  # document tool also links these shipping objects.
  add_library(LokaCommonShippingCompileTest OBJECT
    ${LOKA_COMMON_SOURCES}
  )
  loka_enable_warnings(LokaCommonShippingCompileTest)
  # add_definitions(-DTEST_BUILD) is directory-scoped, so this target has to
  # take the define back off. Consumers must see the same header configuration.
  target_compile_options(LokaCommonShippingCompileTest PUBLIC
    -UTEST_BUILD
    -ULOKA_DIAG
  )
  target_include_directories(LokaCommonShippingCompileTest PUBLIC
    ${PROJECT_SOURCE_DIR}/common
    ${PROJECT_SOURCE_DIR}/tools
  )
  set_target_properties(LokaCommonShippingCompileTest PROPERTIES
    CXX_STANDARD 98
    CXX_STANDARD_REQUIRED YES
  )

  set(LOKA_NULL_TEST_SOURCES ${LOKA_SHARED_TEST_SOURCES})
  list(FILTER LOKA_NULL_TEST_SOURCES INCLUDE REGEX "/tests/platform/null/.*\\.cpp$")

  if(TEST_BUILD AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(DocumentPage example/DocumentPage/main.cpp)
    target_link_libraries(DocumentPage PRIVATE LokaCommonShippingCompileTest)
    set_target_properties(DocumentPage PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
    loka_enable_warnings(DocumentPage)
    add_test(NAME testDocumentPageGolden COMMAND python3 -c
      "import pathlib, subprocess, sys; sys.exit(subprocess.check_output([sys.argv[1]]) != pathlib.Path(sys.argv[2]).read_bytes())"
      $<TARGET_FILE:DocumentPage> ${PROJECT_SOURCE_DIR}/example/DocumentPage/FieldGuide.md)
    add_test(NAME testDocumentPageHtmlGolden COMMAND python3 -c
      "import pathlib, subprocess, sys; sys.exit(subprocess.check_output([sys.argv[1], '--html']) != pathlib.Path(sys.argv[2]).read_bytes())"
      $<TARGET_FILE:DocumentPage> ${PROJECT_SOURCE_DIR}/example/DocumentPage/FieldGuide.html)

    add_test(NAME testDocumentPageMap COMMAND python3
      ${PROJECT_SOURCE_DIR}/tests/scripts/DocumentPageMap.py ${PROJECT_SOURCE_DIR}/example/DocumentPage)
    add_test(NAME testDocumentImageParseBack COMMAND python3
      ${PROJECT_SOURCE_DIR}/tests/scripts/DocumentImageParseBack.py $<TARGET_FILE:DocumentPage>)
    set_tests_properties(testDocumentImageParseBack PROPERTIES SKIP_RETURN_CODE 77)

    if(NOT CMAKE_CROSSCOMPILING)
      add_executable(SmirkdownEditShell
        ${PROJECT_SOURCE_DIR}/tests/SmirkdownEditShell.cpp
        ${PROJECT_SOURCE_DIR}/tests/TestingHooks.cpp
        ${LOKA_NULL_TEST_SOURCES})
      target_include_directories(SmirkdownEditShell PRIVATE ${PROJECT_SOURCE_DIR}/example/SmirkdownEdit/src)
      target_link_libraries(SmirkdownEditShell PRIVATE LokaCommonTesting)
      set_target_properties(SmirkdownEditShell PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
      target_compile_options(SmirkdownEditShell PRIVATE -fno-exceptions -fno-rtti)
      loka_enable_warnings(SmirkdownEditShell)
      add_test(NAME testSmirkdownEditShell COMMAND SmirkdownEditShell)

      # Boots the example's own config on the Null rail. The checked-in catalog
      # stands in for the generated Pictures.hpp, so no host tool is involved.
      add_executable(DocumentPageMapActivation
        ${PROJECT_SOURCE_DIR}/tests/DocumentPageMapActivation.cpp
        ${PROJECT_SOURCE_DIR}/tests/TestingHooks.cpp
        ${LOKA_NULL_TEST_SOURCES})
      target_include_directories(DocumentPageMapActivation PRIVATE
        ${PROJECT_SOURCE_DIR}/example/DocumentPage
        ${PROJECT_SOURCE_DIR}/tests/picture-pack/modern)
      target_link_libraries(DocumentPageMapActivation PRIVATE LokaCommonTesting)
      set_target_properties(DocumentPageMapActivation PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
      target_compile_options(DocumentPageMapActivation PRIVATE -fno-exceptions -fno-rtti)
      loka_enable_warnings(DocumentPageMapActivation)
      add_test(NAME testDocumentPageMapActivation COMMAND DocumentPageMapActivation)

      set(docgen_tests ${PROJECT_SOURCE_DIR}/tests/docgen)
      set(docgen_guide ${PROJECT_SOURCE_DIR}/example/DocumentPage)
      set(docgen_output ${CMAKE_CURRENT_BINARY_DIR}/docgen)
      file(MAKE_DIRECTORY ${docgen_output})

      add_executable(LokaDocGen tools/docgen/main.cpp)
      add_subdirectory(tools/pictgen)
      add_subdirectory(tests/pictgen)
      add_executable(DocGenLimitedWrite ${docgen_tests}/LimitedWrite.cpp)
      add_executable(DocGenFieldGuideRender ${docgen_tests}/Render.cpp)
      target_include_directories(DocGenFieldGuideRender PRIVATE ${docgen_guide})
      target_compile_definitions(DocGenFieldGuideRender PRIVATE
        DOCGEN_HEADER="FieldGuide.generated.hpp" DOCGEN_PAGE=FieldGuidePage)

      set(docgen_renders DocGenFieldGuideRender)
      foreach(case Literal ListSiblings Ordinal99 QuoteBlocks PipeParagraphs Inline CompoundLink)
        set(header ${case}.generated.hpp)
        add_custom_command(OUTPUT ${docgen_output}/${header}
          COMMAND LokaDocGen ${docgen_tests}/${case}.md ${docgen_output}/${header} ${case}Page
          DEPENDS LokaDocGen ${docgen_tests}/${case}.md VERBATIM)
        set(target DocGen${case}Render)
        add_executable(${target} ${docgen_tests}/Render.cpp ${docgen_output}/${header})
        target_include_directories(${target} PRIVATE ${docgen_output})
        if(case STREQUAL "Literal")
          set(header LiteralFixture.hpp)
          target_include_directories(${target} PRIVATE ${docgen_guide})
          target_compile_options(${target} PRIVATE -trigraphs)
        endif()
        target_compile_definitions(${target} PRIVATE DOCGEN_HEADER="${header}" DOCGEN_PAGE=${case}Page)
        list(APPEND docgen_renders ${target})
        add_test(NAME testDocGen${case} COMMAND ${CMAKE_COMMAND}
          -DCASE=Fixture -DEXPECTED=${docgen_tests}/${case}.md -DRENDER=$<TARGET_FILE:${target}>
          -DWORK=${docgen_output}/${case} -P ${docgen_tests}/Compare.cmake)
      endforeach()
      add_test(NAME testDocGenCompoundLinkHtml COMMAND ${CMAKE_COMMAND}
        -DCASE=Html -DEXPECTED=${docgen_tests}/CompoundLink.html -DRENDER=$<TARGET_FILE:DocGenCompoundLinkRender>
        -DWORK=${docgen_output}/CompoundLinkHtml -P ${docgen_tests}/Compare.cmake)
      set(refusal_header ${docgen_output}/RefuseAppend.generated.hpp)
      add_custom_command(OUTPUT ${refusal_header}
        COMMAND ${CMAKE_COMMAND} -DINPUT=${docgen_output}/CompoundLink.generated.hpp -DOUTPUT=${refusal_header}
          -P ${docgen_tests}/RefuseAppend.cmake
        DEPENDS ${docgen_output}/CompoundLink.generated.hpp ${docgen_tests}/RefuseAppend.cmake VERBATIM)
      add_executable(DocGenRefuseAppend ${docgen_tests}/Render.cpp ${refusal_header})
      target_include_directories(DocGenRefuseAppend PRIVATE ${docgen_output})
      target_compile_definitions(DocGenRefuseAppend PRIVATE
        DOCGEN_HEADER="RefuseAppend.generated.hpp" DOCGEN_PAGE=CompoundLinkPage)
      list(APPEND docgen_renders DocGenRefuseAppend)
      add_test(NAME testDocGenRefuseAppend COMMAND ${CMAKE_COMMAND}
        -DCASE=RefuseAppend -DRENDER=$<TARGET_FILE:DocGenRefuseAppend>
        -DWORK=${docgen_output}/RefuseAppend -P ${docgen_tests}/Compare.cmake)
      foreach(target ${docgen_renders})
        target_link_libraries(${target} PRIVATE LokaCommonShippingCompileTest)
      endforeach()
      foreach(target LokaDocGen DocGenLimitedWrite ${docgen_renders})
        set_target_properties(${target} PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS OFF)
        target_compile_options(${target} PRIVATE -fno-exceptions)
        loka_enable_warnings(${target})
      endforeach()

      foreach(case Freshness Markdown Html)
        add_test(NAME testDocGen${case} COMMAND ${CMAKE_COMMAND}
          -DCASE=${case} -DGEN=$<TARGET_FILE:LokaDocGen> -DGUIDE=${docgen_guide}
          -DRENDER=$<TARGET_FILE:DocGenFieldGuideRender>
          -DWORK=${docgen_output}/${case} -P ${docgen_tests}/Compare.cmake)
      endforeach()
      foreach(case Refusals AtomicWrite)
        add_test(NAME testDocGen${case} COMMAND ${CMAKE_COMMAND} -DGEN=$<TARGET_FILE:LokaDocGen>
          -DLIMIT=$<TARGET_FILE:DocGenLimitedWrite> -DWORK=${docgen_output}/${case} -P ${docgen_tests}/${case}.cmake)
      endforeach()
    endif()

    add_executable(DocumentSite example/DocumentSite/main.cpp)
    add_executable(DocumentSiteFixture tests/DocumentSiteFixture.cpp)
    add_executable(LokaSite site/main.cpp)
    foreach(target DocumentSite DocumentSiteFixture LokaSite)
      target_link_libraries(${target} PRIVATE LokaCommonShippingCompileTest)
      set_target_properties(${target} PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
      loka_enable_warnings(${target})
    endforeach()
    add_test(NAME testDocumentSiteRender COMMAND DocumentSiteFixture)
    foreach(case Output Refusal Files Parse)
      add_test(NAME testDocumentSite${case} COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/DocumentSite.py
        ${case} $<TARGET_FILE:DocumentSite> $<TARGET_FILE:DocumentSiteFixture> ${PROJECT_SOURCE_DIR}/example/DocumentSite
        ${PROJECT_SOURCE_DIR}/tools/site/site.css)
    endforeach()
    foreach(case Files Pages Links Parse)
      add_test(NAME testLokaSite${case} COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/LokaSite.py
        ${case} $<TARGET_FILE:LokaSite> ${PROJECT_SOURCE_DIR}/tools/site/site.css)
    endforeach()
    set_tests_properties(testDocumentSiteParse testLokaSiteParse PROPERTIES SKIP_RETURN_CODE 77)
  endif()

  add_library(LokaCommonTesting STATIC
    ${LOKA_COMMON_SOURCES}
  )
  loka_enable_warnings(LokaCommonTesting)
  target_link_libraries(LokaCommonTesting PUBLIC LokaContractTestEnvironment)
  set_target_properties(LokaCommonTesting PROPERTIES
    CXX_STANDARD 98
    CXX_STANDARD_REQUIRED YES
  )

  set(LOKA_CONTRACT_TEST_SOURCES ${LOKA_SHARED_TEST_SOURCES})
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/FlowDslTests\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/OwnershipDumpTests\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/FlowDslTestMain\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/HelloWorldScenarioTests\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/scenarios/HelloWorldScenarios\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/standalone/HelloWorldStandaloneFlowAppConfig\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/TutorialScenarioTests\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/scenarios/TutorialScenarios\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/standalone/TutorialStandaloneFlowAppConfig\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/MineSweeperScenarioTests\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/scenarios/MineSweeperScenarios\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/standalone/MineSweeperStandaloneFlowAppConfig\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/FloppyBirdScenarioTests\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/scenarios/FloppyBirdScenarios\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/standalone/FloppyBirdStandaloneFlowAppConfig\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/StartupScenarioTests\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/scenarios/StartupScenarios\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/ScenarioReelTests\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/StandalonePerformanceTests\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/standalone/StandalonePerformance\\.cpp$")
  list(FILTER LOKA_CONTRACT_TEST_SOURCES EXCLUDE REGEX "/tests/scenarios/RectSurfaceScenarioObservation\\.cpp$")

  add_executable(LokaContractTests
    ${PROJECT_SOURCE_DIR}/tests/FileImageViewTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/ContractTestMain.cpp
    ${LOKA_CONTRACT_TEST_SOURCES}
  )
  target_link_options(LokaContractTests PRIVATE -Wl,--wrap=fopen)
  target_compile_definitions(LokaContractTests PRIVATE LOKA_FILE_IMAGE_TESTS)
  loka_enable_warnings(LokaContractTests)
  set_target_properties(LokaContractTests PROPERTIES
    CXX_STANDARD 98
    CXX_STANDARD_REQUIRED YES
  )
  target_link_libraries(LokaContractTests PRIVATE LokaCommonTesting)

  add_executable(LokaScenarioTests
    ${PROJECT_SOURCE_DIR}/tests/ScenarioTestMain.cpp
    ${PROJECT_SOURCE_DIR}/tests/TestingHooks.cpp
    ${PROJECT_SOURCE_DIR}/tests/FlowDslTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/OwnershipDumpTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/HelloWorldScenarioTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/ScenarioReelTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/StandalonePerformanceTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/scenarios/ScenarioTypes.cpp
    ${PROJECT_SOURCE_DIR}/tests/standalone/StandalonePerformance.cpp
    ${PROJECT_SOURCE_DIR}/tests/scenarios/ScenarioReel.cpp
    ${PROJECT_SOURCE_DIR}/tests/scenarios/HelloWorldScenarios.cpp
    ${PROJECT_SOURCE_DIR}/tests/TutorialScenarioTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/scenarios/TutorialScenarios.cpp
    ${PROJECT_SOURCE_DIR}/tests/standalone/TutorialStandaloneFlowAppConfig.cpp
    ${PROJECT_SOURCE_DIR}/tests/MineSweeperScenarioTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/scenarios/MineSweeperScenarios.cpp
    ${PROJECT_SOURCE_DIR}/tests/standalone/MineSweeperStandaloneFlowAppConfig.cpp
    ${PROJECT_SOURCE_DIR}/tests/FloppyBirdScenarioTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/scenarios/FloppyBirdScenarios.cpp
    ${PROJECT_SOURCE_DIR}/tests/scenarios/RectSurfaceScenarioObservation.cpp
    ${PROJECT_SOURCE_DIR}/tests/standalone/FloppyBirdStandaloneFlowAppConfig.cpp
    ${PROJECT_SOURCE_DIR}/tests/StartupScenarioTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/scenarios/StartupScenarios.cpp
    ${PROJECT_SOURCE_DIR}/tests/platform/null/NullScenePlatformController.cpp
    ${PROJECT_SOURCE_DIR}/tests/platform/null/NullPlatformContext.cpp
    ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullButtonContext.cpp
    ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullEditTextContext.cpp
    ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullTextEditorContext.cpp
    ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullTextDocumentViewContext.cpp
    ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullScrollBarContext.cpp
    ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullTextMetrics.cpp
    ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullAttributedTextContext.cpp
    ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullTextContext.cpp
    ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullRectSurfaceContext.cpp
    ${PROJECT_SOURCE_DIR}/tests/standalone/HelloWorldStandaloneFlowAppConfig.cpp
    ${PROJECT_SOURCE_DIR}/tests/standalone/StandaloneScenarioSupport.cpp
    ${PROJECT_SOURCE_DIR}/example/HelloWorld/src/MainNode.cpp
  )
  loka_enable_warnings(LokaScenarioTests)
  target_include_directories(LokaScenarioTests PRIVATE
    ${PROJECT_SOURCE_DIR}/tests
    ${PROJECT_SOURCE_DIR}/example/SimpleViewer/src
    ${PROJECT_SOURCE_DIR}/example/HelloWorld/src
    ${PROJECT_SOURCE_DIR}/example/Tutorial/src
    ${PROJECT_SOURCE_DIR}/example/MineSweeper/src
    ${PROJECT_SOURCE_DIR}/example/FloppyBird/src
    ${PROJECT_SOURCE_DIR}/tools
  )
  set_target_properties(LokaScenarioTests PROPERTIES
    CXX_STANDARD 98
    CXX_STANDARD_REQUIRED YES
  )
  target_compile_definitions(LokaScenarioTests PRIVATE TEST_BUILD)
  target_link_libraries(LokaScenarioTests PRIVATE LokaCommonTesting)
  # Exercise nullable clone allocations without adding a production allocation door.
  target_compile_definitions(LokaContractTests PRIVATE LOKA_CARD_CLONE_FAULT_PINS)
  target_compile_options(LokaContractTests PRIVATE -fcheck-new)
  if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    target_link_options(LokaContractTests PRIVATE -Wl,--wrap=_Znwm)
  else()
    target_link_options(LokaContractTests PRIVATE -Wl,--wrap=_Znwj)
  endif()
  # GNU LP64 member ABI: exercise bag entry, selection and cleanup at the reader seam.
  if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    target_compile_definitions(LokaContractTests PRIVATE LOKA_BAG_READ_FAULT_PINS)
    target_link_options(LokaContractTests PRIVATE
      -Wl,--wrap=_ZN4loka4core8resource4lrpk6Reader11readBagIntoEmPhm
      -Wl,--wrap=_ZNK4loka4core8resource4lrpk6Reader3getEmRKNS2_5FactsERNS2_5AssetE
      -Wl,--wrap=_ZN4loka4core8resource4lrpk6Reader8closeBagEm)
  endif()
  # Characterize the real adapter/seam with deterministic stdio failures.
  # Wrapping is confined to this Linux test executable, never a core library.
  target_compile_definitions(LokaScenarioTests PRIVATE LOKA_FILE_READ_FAULT_PINS)
  target_link_options(LokaScenarioTests PRIVATE
    -Wl,--wrap=fseek -Wl,--wrap=ftell -Wl,--wrap=fread -Wl,--wrap=ferror -Wl,--wrap=fclose)


  function(loka_add_vehicle_presentation_test target_name source_file example_include_dir test_name)
    add_executable(${target_name}
      ${PROJECT_SOURCE_DIR}/tests/scenarios/${source_file}
      ${PROJECT_SOURCE_DIR}/tests/TestingHooks.cpp
      ${PROJECT_SOURCE_DIR}/tests/platform/null/NullPlatformContext.cpp
      ${PROJECT_SOURCE_DIR}/tests/platform/null/NullScenePlatformController.cpp
      ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullButtonContext.cpp
      ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullEditTextContext.cpp
      ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullTextEditorContext.cpp
      ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullTextDocumentViewContext.cpp
      ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullScrollBarContext.cpp
      ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullTextMetrics.cpp
      ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullAttributedTextContext.cpp
      ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullTextContext.cpp
      ${PROJECT_SOURCE_DIR}/tests/platform/null/context/NullRectSurfaceContext.cpp
    )
    loka_enable_warnings(${target_name})
    target_include_directories(${target_name} PRIVATE
      ${PROJECT_SOURCE_DIR}/common
      ${PROJECT_SOURCE_DIR}/tests
      ${PROJECT_SOURCE_DIR}/${example_include_dir}
    )
    set_target_properties(${target_name} PROPERTIES
      CXX_STANDARD 98
      CXX_STANDARD_REQUIRED YES
    )
    target_compile_definitions(${target_name} PRIVATE TEST_BUILD)
    target_link_libraries(${target_name} PRIVATE LokaCommonTesting)
    add_test(NAME ${test_name} COMMAND $<TARGET_FILE:${target_name}>)
  endfunction()

  loka_add_vehicle_presentation_test(
    LokaTutorialVehiclePresentationTest
    TutorialVehiclePresentationTest.cpp
    example/Tutorial/src
    testTutorialVehiclePresentationUsesExampleDeclaration)
  loka_add_vehicle_presentation_test(
    LokaMineSweeperVehiclePresentationTest
    MineSweeperVehiclePresentationTest.cpp
    example/MineSweeper/src
    testMineSweeperVehiclePresentationUsesExampleDeclaration)
  loka_add_vehicle_presentation_test(
    LokaFloppyBirdVehiclePresentationTest
    FloppyBirdVehiclePresentationTest.cpp
    example/FloppyBird/src
    testFloppyBirdVehiclePresentationUsesExampleDeclaration)
  loka_add_vehicle_presentation_test(
    LokaScrapbookVehiclePresentationTest
    ScrapbookVehiclePresentationTest.cpp
    example/ScrapbookUI/src
    testScrapbookVehiclePresentationUsesExampleDeclaration)
  target_sources(LokaScrapbookVehiclePresentationTest PRIVATE
    ${PROJECT_SOURCE_DIR}/example/ScrapbookUI/src/ScrapbookPackage.cpp
  )
  target_include_directories(LokaScrapbookVehiclePresentationTest BEFORE PRIVATE
    ${LOKA_SCRAPBOOK_R_HEADER_DIR}
  )

  # Allocation ratchet (tests/alloc-ratchet, grown from probe/zero-alloc-pin).
  # Its own binary because it replaces the global operator new/delete to
  # census heap allocations; that replacement must not perturb the other
  # test executables. Asserts steady-state per-interaction allocations stay
  # under a fixed budget (a ceiling, not a target); prints the per-stack
  # census only when the ratchet trips.
  add_executable(LokaAllocPinTests
    ${LOKA_NULL_TEST_SOURCES}
    ${PROJECT_SOURCE_DIR}/tests/TestingHooks.cpp
    ${PROJECT_SOURCE_DIR}/tests/AllocPinMain.cpp
    ${PROJECT_SOURCE_DIR}/tests/AllocPinTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/LazyViewTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/LazyVariableListTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/LazyMatchTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/SmallObjectPoolTests.cpp
    ${PROJECT_SOURCE_DIR}/tests/StateTrackerAllocationTests.cpp
    ${PROJECT_SOURCE_DIR}/example/HelloWorld/src/MainNode.cpp
  )
  loka_enable_warnings(LokaAllocPinTests)
  target_include_directories(LokaAllocPinTests PRIVATE
    ${PROJECT_SOURCE_DIR}/tests
    ${PROJECT_SOURCE_DIR}/example/HelloWorld/src
    ${PROJECT_SOURCE_DIR}/tools
  )
  set_target_properties(LokaAllocPinTests PROPERTIES
    CXX_STANDARD 98
    CXX_STANDARD_REQUIRED YES
  )
  target_compile_definitions(LokaAllocPinTests PRIVATE TEST_BUILD LOKA_STATE_TRACKER_ALLOC_CENSUS LOKA_LAZYFLEX_ALLOC_CENSUS)
  target_link_libraries(LokaAllocPinTests PRIVATE LokaCommonTesting)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    # Export symbols so backtrace_symbols can attribute census stacks.
    target_link_options(LokaAllocPinTests PRIVATE -rdynamic)
  endif()

  # Separate host simulation of Classic pool routing; original heap ratchets stay intact.
  get_target_property(LOKA_UPSTREAM_PIN_SOURCES LokaAllocPinTests SOURCES)
  add_executable(LokaUpstreamGaugePins ${LOKA_UPSTREAM_PIN_SOURCES}
    ${PROJECT_SOURCE_DIR}/tests/SeatReservationTests.cpp)
  loka_enable_warnings(LokaUpstreamGaugePins)
  target_include_directories(LokaUpstreamGaugePins PRIVATE tests example/HelloWorld/src tools)
  set_target_properties(LokaUpstreamGaugePins PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  target_compile_definitions(LokaUpstreamGaugePins PRIVATE TEST_BUILD
    LOKA_STATE_TRACKER_ALLOC_CENSUS LOKA_LAZYFLEX_ALLOC_CENSUS LOKA_UPSTREAM_GAUGE_PIN)
  target_link_libraries(LokaUpstreamGaugePins PRIVATE LokaCommonTesting)
  add_test(NAME LokaUpstreamGaugePins COMMAND LokaUpstreamGaugePins)

  set(_toolbox_null_host_sources
    tests/platform/null/NullPlatformContext.cpp
    tests/platform/null/NullScenePlatformController.cpp
    tests/platform/null/context/NullButtonContext.cpp
    tests/platform/null/context/NullEditTextContext.cpp
    tests/platform/null/context/NullTextEditorContext.cpp
    tests/platform/null/context/NullTextDocumentViewContext.cpp
    tests/platform/null/context/NullScrollBarContext.cpp
    tests/platform/null/context/NullTextMetrics.cpp
    tests/platform/null/context/NullAttributedTextContext.cpp
    tests/platform/null/context/NullTextContext.cpp
    tests/platform/null/context/NullRectSurfaceContext.cpp)

  add_executable(LokaToolboxOpenURLTests tests/toolbox/host/ToolboxOpenURLHostTests.cpp
    apple/toolbox/src/ToolboxOpenURL.cpp)
  target_include_directories(LokaToolboxOpenURLTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_link_libraries(LokaToolboxOpenURLTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxOpenURLTests)
  set_target_properties(LokaToolboxOpenURLTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  foreach(pin outcomes dispatch words)
    add_test(NAME testToolboxOpenURL_${pin} COMMAND LokaToolboxOpenURLTests ${pin})
  endforeach()
  foreach(pin outermost inherited)
    add_test(NAME testToolboxIterationEntry_${pin} COMMAND LokaToolboxIterationTests ${pin})
  endforeach()
  add_test(NAME testToolboxPresentURL_quit-focus COMMAND LokaToolboxFocusTests url-quit-focus)
  foreach(pin dialog delivery quit background quit-delivery)
    add_test(NAME testToolboxPresentURL_${pin} COMMAND LokaToolboxFileChoiceTests url-${pin})
  endforeach()

  add_executable(LokaToolboxIterationTests tests/toolbox/host/ToolboxIterationHostTests.cpp apple/toolbox/src/ToolboxUnicodeStartup.cpp)
  target_include_directories(LokaToolboxIterationTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_options(LokaToolboxIterationTests PRIVATE -fno-exceptions -fno-rtti)
  loka_enable_warnings(LokaToolboxIterationTests)
  set_target_properties(LokaToolboxIterationTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME LokaToolboxIterationTests COMMAND LokaToolboxIterationTests)

  add_executable(LokaToolboxUnicodeStartupTests
    tests/toolbox/host/ToolboxUnicodeStartupHostTests.cpp
    apple/toolbox/src/ToolboxUnicodeStartup.cpp
    tests/toolbox/host/ToolboxTextensionFake.cpp)
  target_include_directories(LokaToolboxUnicodeStartupTests PRIVATE
    tests/toolbox/host/unicode tests/toolbox/host/startup tests/toolbox/host tests/toolbox/host/oom apple/toolbox/src tests)
  target_compile_definitions(LokaToolboxUnicodeStartupTests PRIVATE LOKA_TOOLBOX_UNICODE=1)
  target_compile_options(LokaToolboxUnicodeStartupTests PRIVATE -fno-exceptions -fno-rtti -Wno-multichar)
  loka_enable_warnings(LokaToolboxUnicodeStartupTests)
  set_target_properties(LokaToolboxUnicodeStartupTests PROPERTIES
    CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME LokaToolboxUnicodeStartupTests COMMAND LokaToolboxUnicodeStartupTests)

  add_executable(LokaToolboxUnicodeLedgerTests
    tests/toolbox/host/ToolboxUnicodeLedgerHostTests.cpp
    tests/toolbox/host/ToolboxTextensionFake.cpp
    tests/TestingHooks.cpp
    apple/toolbox/src/ToolboxUnicodeEditorLedger.cpp)
  target_sources(LokaToolboxUnicodeLedgerTests PRIVATE
    tests/toolbox/host/ToolboxUnicodeTeardownHostTests.cpp
    ${_toolbox_null_host_sources})
  target_include_directories(LokaToolboxUnicodeLedgerTests PRIVATE
    tests/toolbox/host/unicode tests/toolbox/host/startup tests/toolbox/host
    tests/toolbox/host/oom apple/toolbox/src tests)
  target_compile_definitions(LokaToolboxUnicodeLedgerTests PRIVATE LOKA_TOOLBOX_UNICODE=1)
  target_compile_options(LokaToolboxUnicodeLedgerTests PRIVATE -fno-exceptions -fno-rtti -Wno-multichar
    -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxUnicodeHost.hpp)
  target_link_libraries(LokaToolboxUnicodeLedgerTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxUnicodeLedgerTests)
  set_target_properties(LokaToolboxUnicodeLedgerTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME LokaToolboxUnicodeLedgerTests COMMAND LokaToolboxUnicodeLedgerTests)

  add_executable(LokaToolboxOutOfMemoryTests
    tests/toolbox/host/ToolboxOutOfMemoryHostTests.cpp
    apple/toolbox/src/ToolboxSuddenTerminate.cpp
    apple/toolbox/src/ToolboxOutOfMemory.cpp
    apple/toolbox/src/ToolboxDialogConstruction.cpp
    apple/toolbox/src/ToolboxReserveGrowZone.cpp)
  target_include_directories(LokaToolboxOutOfMemoryTests PRIVATE
    tests/toolbox/host/oom tests/toolbox/host/startup apple/toolbox/src tests)
  target_compile_options(LokaToolboxOutOfMemoryTests PRIVATE -fno-exceptions -fno-rtti)
  loka_enable_warnings(LokaToolboxOutOfMemoryTests)
  set_target_properties(LokaToolboxOutOfMemoryTests PROPERTIES
    CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME LokaToolboxOutOfMemoryTests COMMAND LokaToolboxOutOfMemoryTests)
  add_test(NAME LokaToolboxOutOfMemoryWiring
    COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/toolbox/host/CheckOutOfMemoryWiring.py
      ${PROJECT_SOURCE_DIR})

  # Exercise the Classic source itself against a host Memory Manager substitute.
  add_executable(LokaToolboxMemorySourceTests tests/ToolboxMemorySourceTests.cpp
    apple/toolbox/src/ToolboxReserveGrowZone.cpp)
  target_link_libraries(LokaToolboxMemorySourceTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxMemorySourceTests)
  target_include_directories(LokaToolboxMemorySourceTests PRIVATE
    tests/support/classic-memory tests apple/toolbox/src common)
  set_target_properties(LokaToolboxMemorySourceTests PROPERTIES
    CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME LokaToolboxMemorySourceTests COMMAND LokaToolboxMemorySourceTests)

  # Dedicated Classic file slice: never link common objects built without
  # LOKA_RETRO68, which changes File and FileHandle definitions.
  set(LOKA_TOOLBOX_FILE_COMMON_SOURCES ${LOKA_COMMON_SOURCES})
  list(FILTER LOKA_TOOLBOX_FILE_COMMON_SOURCES EXCLUDE REGEX "/platform/GenericString\\.cpp$")
  add_executable(LokaToolboxFileChoiceTests
    tests/toolbox/host/ToolboxFileChoiceHostTests.cpp
    ${_toolbox_null_host_sources}
    apple/toolbox/src/ToolboxUnicodeStartup.cpp
    tests/toolbox/host/ToolboxFileHost.cpp
    apple/toolbox/src/ToolboxFileChoice.cpp
    apple/toolbox/src/platform/ToolboxPascalText.cpp
    apple/toolbox/src/platform/ToolboxUtf8Bytes.cpp
    apple/toolbox/src/ToolboxByteSource.cpp
    apple/toolbox/src/ToolboxString.cpp
    apple/toolbox/src/platform/ToolboxAppLocation.cpp
    apple/toolbox/src/platform/ToolboxFileIO.cpp
    apple/toolbox/src/ToolboxBusy.cpp
    apple/toolbox/src/platform/ToolboxHfsName.cpp
    apple/toolbox/src/platform/ToolboxMacRoman.cpp
    ${LOKA_TOOLBOX_FILE_COMMON_SOURCES}
    tests/TestingHooks.cpp
    apple/toolbox/src/context/ToolboxOpenFileDialogContext.cpp
    apple/toolbox/src/context/ToolboxConfirmDialogContext.cpp
    apple/toolbox/src/ToolboxPendingDialogs.cpp
    apple/toolbox/src/ToolboxDialogConstruction.cpp)

  target_include_directories(LokaToolboxFileChoiceTests PRIVATE
    tests/toolbox/host/dialog tests/toolbox/host tests apple/toolbox/src common tools example/SimpleViewer/src)
  target_compile_definitions(LokaToolboxFileChoiceTests PRIVATE LOKA_RETRO68=1)
  target_compile_options(LokaToolboxFileChoiceTests PRIVATE -fno-exceptions -fno-rtti
    -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxFileChoiceHost.hpp)
  loka_enable_warnings(LokaToolboxFileChoiceTests)
  set_target_properties(LokaToolboxFileChoiceTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  foreach(_file_case image-path tuple single application viewer smirky refused collision-ab collision-ba decoy canonical validation allocation display copies dialog validity busy prepare prepare-refuses-write save save-retarget present-document-type-open present-document-type-save present-document-type-refusal present-document-type-retarget present-render present-update present-detach present-destroy present-close present-background present-quit present-fifo present-two-windows present-modal-destroy-suppresses present-save present-reattach present-props present-lifecycle present-borrow present-controller present-no-group present-retire present-phase present-snapshot present-non-toolbox present-show present-scene-replace present-quit-delivery confirm-present-maps-items mixed-fifo-order confirm-newdialog-failure-seals-error close-during-pending-revokes-both-payloads confirm-lifecycle confirm-retarget confirm-modal-destroy-suppresses confirm-items-failure-seals-error confirm-retarget-channels confirm-seals-before-admission confirm-filter-failure-seals-error)
    add_test(NAME testToolboxFileChoice_${_file_case} COMMAND LokaToolboxFileChoiceTests ${_file_case})
  endforeach()

  # The sentinel teardown refusal must remain safe when lifecycle auditing is off.
  get_target_property(_dialog_sources LokaToolboxFileChoiceTests SOURCES)
  add_executable(LokaToolboxFileChoiceReleaseTests ${_dialog_sources})
  target_include_directories(LokaToolboxFileChoiceReleaseTests PRIVATE
    tests/toolbox/host/dialog tests/toolbox/host tests apple/toolbox/src common tools example/SimpleViewer/src)
  target_compile_definitions(LokaToolboxFileChoiceReleaseTests PRIVATE LOKA_RETRO68=1)
  target_compile_options(LokaToolboxFileChoiceReleaseTests PRIVATE -fno-exceptions -fno-rtti
    -ULOKA_LIFECYCLE_AUDIT
    -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxFileChoiceHost.hpp)
  loka_enable_warnings(LokaToolboxFileChoiceReleaseTests)
  set_target_properties(LokaToolboxFileChoiceReleaseTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME testToolboxFileChoice_present-list-destroy
    COMMAND LokaToolboxFileChoiceReleaseTests present-list-destroy)

  add_executable(LokaToolboxBoxLayoutTests
    tests/toolbox/host/ToolboxBoxLayoutHostTests.cpp
    apple/toolbox/src/context/ToolboxClipBoxContext.cpp
    apple/toolbox/src/ToolboxNodeDispatch.cpp
    apple/toolbox/src/ToolboxPlatformLayoutHandlers.cpp tests/TestingHooks.cpp)
  target_include_directories(LokaToolboxBoxLayoutTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_options(LokaToolboxBoxLayoutTests PRIVATE
    -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxBoxLayoutHost.hpp)
  target_link_libraries(LokaToolboxBoxLayoutTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxBoxLayoutTests)
  set_target_properties(LokaToolboxBoxLayoutTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  foreach(_box_path handler fallback)
    foreach(_box_case normal nested fixed empty small equal zero negative scroll-refusal scroll-limit natural-row)
      add_test(NAME testToolboxBox_${_box_path}_${_box_case}
        COMMAND LokaToolboxBoxLayoutTests ${_box_path} ${_box_case})
    endforeach()
  endforeach()

  foreach(_range_case scroll-refusal scroll-limit)
    foreach(_range_path handler fallback)
      foreach(_range_kind row row-advance row-offset grid)
        add_test(NAME testToolboxResult_${_range_kind}_${_range_path}_${_range_case}
          COMMAND LokaToolboxBoxLayoutTests ${_range_path} ${_range_kind} ${_range_case})
      endforeach()
    endforeach()
    add_test(NAME testToolboxResult_band_handler_${_range_case}
      COMMAND LokaToolboxBoxLayoutTests handler band ${_range_case})
  endforeach()

  foreach(_stack_axis column row)
    add_test(NAME testToolboxLayout_derived-${_stack_axis}
      COMMAND LokaToolboxBoxLayoutTests handler derived-${_stack_axis})
  endforeach()
  add_test(NAME testToolboxLayout_null-controller
    COMMAND LokaToolboxBoxLayoutTests null-controller abort)

  add_executable(LokaToolboxRectSurfaceTests
    tests/toolbox/host/ToolboxRectSurfaceHostTests.cpp
    apple/toolbox/src/context/ToolboxClipBoxContext.cpp
    apple/toolbox/src/ToolboxNodeDispatch.cpp
    apple/toolbox/src/ToolboxPlatformLayoutHandlers.cpp
    apple/toolbox/src/context/ToolboxProjectedNodeContext.cpp
    apple/toolbox/src/context/ToolboxRectSurfaceContext.cpp
    tests/TestingHooks.cpp)
  target_include_directories(LokaToolboxRectSurfaceTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_definitions(LokaToolboxRectSurfaceTests PRIVATE LOKA_HOST_RECT_SURFACE)
  target_compile_options(LokaToolboxRectSurfaceTests PRIVATE
    -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxBoxLayoutHost.hpp)
  target_link_libraries(LokaToolboxRectSurfaceTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxRectSurfaceTests)
  set_target_properties(LokaToolboxRectSurfaceTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  foreach(_surface_case bottom right spacing limit normal scroll-bottom sprite-overflow sprite-normal sprite-outside sprite-negative dirty-current dirty-history region paint-missing paint-dirty-missing paint-disjoint paint-fallback paint-query paint-clip paint-repair)
    add_test(NAME testToolboxRectSurface_${_surface_case} COMMAND LokaToolboxRectSurfaceTests ${_surface_case})
  endforeach()

  # Production QuickDraw projection against a deterministic host OS fixture.
  add_executable(LokaToolboxAttributedTextTests
    apple/toolbox/src/context/ToolboxRibbonGroupEdgeContext.cpp
    apple/toolbox/src/context/ToolboxCardBandContext.cpp
    apple/toolbox/src/context/ToolboxClipBoxContext.cpp
    tests/toolbox/host/ToolboxAttributedTextHostTests.cpp
    tests/toolbox/host/ToolboxHost.cpp
    apple/toolbox/src/ToolboxUnicodeStartup.cpp
    apple/toolbox/src/ToolboxUnicodeEditorLedger.cpp
    apple/toolbox/src/ToolboxNaturalWidth.cpp
    apple/toolbox/src/ToolboxCharWidthCache.cpp
    tests/toolbox/host/ToolboxScrollViewHost.cpp
    apple/toolbox/src/ToolboxPlatformLayoutHandlers.cpp
    apple/toolbox/src/ToolboxString.cpp
    tests/TestingHooks.cpp
    apple/toolbox/src/context/ToolboxTextEditorContext.cpp
    apple/toolbox/src/context/ToolboxAttributedTextContext.cpp
    apple/toolbox/src/context/ToolboxAttributedTextTable.cpp
    apple/toolbox/src/platform/ToolboxPascalText.cpp
    apple/toolbox/src/platform/ToolboxUtf8Bytes.cpp
    apple/toolbox/src/platform/ToolboxMacRoman.cpp
    apple/toolbox/src/context/ToolboxLayoutUtil.cpp
    apple/toolbox/src/context/ToolboxProjectedNodeContext.cpp
    apple/toolbox/src/ToolboxBuiltInSupport.cpp)
  target_include_directories(LokaToolboxAttributedTextTests PRIVATE
    example/SmirkyCard/src
    tests/toolbox/host tests apple/toolbox/src)
  target_compile_options(LokaToolboxAttributedTextTests PRIVATE
    -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxAttributedTextTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxAttributedTextTests)
  set_target_properties(LokaToolboxAttributedTextTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  foreach(_suppression normal empty partial refused)
    add_test(NAME testToolboxViewportSuppression_${_suppression}
      COMMAND LokaToolboxAttributedTextTests suppression-${_suppression})
  endforeach()
  foreach(_span_case link-hit link-eligibility link-draw span-characterization span-refusals span-links span-cache span-geometry
      span-compensation span-inline-growth span-heap-growth span-underfill span-char-growth span-char-shrink)
    add_test(NAME testToolbox_${_span_case} COMMAND LokaToolboxAttributedTextTests ${_span_case})
  endforeach()
  add_test(NAME testToolboxCharWidth COMMAND LokaToolboxAttributedTextTests char-width)
  add_test(NAME testToolboxToolbarPaint COMMAND LokaToolboxAttributedTextTests toolbar)
  add_test(NAME testToolboxScrollViewX COMMAND LokaToolboxAttributedTextTests scroll-x)
  foreach(_ellipsis_case plain-ellipsis plain-ellipsis-refused attributed-ellipsis attributed-ellipsis-refused)
    add_test(NAME testToolboxText_${_ellipsis_case} COMMAND LokaToolboxAttributedTextTests ${_ellipsis_case})
  endforeach()
  add_test(NAME testToolboxAttributedPartialRefusal COMMAND LokaToolboxAttributedTextTests refusal-partial)
  add_test(NAME testToolboxCardBandRefusal COMMAND LokaToolboxAttributedTextTests refusal-card)
  add_test(NAME testToolboxRibbonRefusal COMMAND LokaToolboxAttributedTextTests refusal-ribbon)
  add_test(NAME testToolboxBusyBatch COMMAND LokaToolboxAttributedTextTests busy-batch)
  add_test(NAME testToolboxBusyBatchNested COMMAND LokaToolboxAttributedTextTests busy-batch-nested)
  add_test(NAME testToolboxAttributedInk COMMAND LokaToolboxAttributedTextTests ink)
  add_test(NAME LokaToolboxAttributedTextTests COMMAND LokaToolboxAttributedTextTests)

  # Gap routing runs the real dispatch and ScrollView body against the OS host neighbors.
  target_sources(LokaToolboxAttributedTextTests PRIVATE tests/toolbox/ToolboxButtonFollowHooks.cpp)
  get_target_property(_gap_host_sources LokaToolboxAttributedTextTests SOURCES)
  list(REMOVE_ITEM _gap_host_sources tests/toolbox/host/ToolboxAttributedTextHostTests.cpp)
  add_executable(LokaToolboxGapTests tests/toolbox/host/ToolboxGapHostTests.cpp
    apple/toolbox/src/debug/ToolboxSceneDebugStats.cpp
    apple/toolbox/src/ToolboxNodeDispatch.cpp ${_gap_host_sources})
  target_include_directories(LokaToolboxGapTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_definitions(LokaToolboxGapTests PRIVATE LOKA_HOST_GAP_DISPATCH LOKA_HOST_CLIP_ALLOCATIONS)
  target_compile_options(LokaToolboxGapTests PRIVATE
    -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxGapTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxGapTests)
  set_target_properties(LokaToolboxGapTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_executable(LokaToolboxScrollRequestTests tests/toolbox/host/ToolboxScrollRequestHostTests.cpp
    apple/toolbox/src/debug/ToolboxSceneDebugStats.cpp
    apple/toolbox/src/ToolboxNodeDispatch.cpp ${_gap_host_sources})
  target_include_directories(LokaToolboxScrollRequestTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_definitions(LokaToolboxScrollRequestTests PRIVATE LOKA_HOST_GAP_DISPATCH LOKA_HOST_CLIP_ALLOCATIONS)
  target_compile_options(LokaToolboxScrollRequestTests PRIVATE
    -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxScrollRequestTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxScrollRequestTests)
  set_target_properties(LokaToolboxScrollRequestTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME testToolboxTextHeight COMMAND LokaToolboxScrollRequestTests text-height)
  foreach(_scroll_request_case y-clamp-short y-clamp-shrink y-clamp-grow range-row range-frame range-carousel empty-rows own-rows delivery end end-grow end-clipped end-y-only end-zero-range clamp cancel input creation heightless no-horizontal stale clipped borrow render two-visits mount zero-range late-refusal)
    add_test(NAME testToolboxScrollRequest_${_scroll_request_case}
      COMMAND LokaToolboxScrollRequestTests ${_scroll_request_case})
  endforeach()

  foreach(_size_case Sentinel Ordinary)
    set(_size_name testToolboxScrollSizeOnly${_size_case}1513)
    add_test(NAME ${_size_name} COMMAND LokaToolboxScrollRequestTests ${_size_name})
  endforeach()

  foreach(_gap_case height-row height-facts column siblings resets row measurement origin edge spans overflow-default root clip-box clip-card clip-unflagged clip-ribbon clip-refusal clip-registry clip-lifecycle clip-foreign-context clip-placement clip-width clip-latest clip-nested clip-admission clip-projection clip-scroll clip-unit clip-card-scroll clip-grid clip-restart clip-partial clip-native clip-result clip-card-unconstrained clip-declared-wider)
    add_test(NAME testToolboxGap_${_gap_case} COMMAND LokaToolboxGapTests ${_gap_case})
  endforeach()

  add_executable(LokaToolboxTextEditorTests tests/toolbox/host/ToolboxTextEditorHostTests.cpp)
  target_compile_definitions(LokaToolboxTextEditorTests PRIVATE LOKA_HOST_EDITOR_SCROLL)
  target_sources(LokaToolboxAttributedTextTests PRIVATE apple/toolbox/src/debug/ToolboxSceneDebugStats.cpp)
  get_target_property(_editor_host_sources LokaToolboxAttributedTextTests SOURCES)
  target_sources(LokaToolboxAttributedTextTests PRIVATE example/SmirkyCard/src/SmirkyMarkup.cpp)
  list(REMOVE_ITEM _editor_host_sources tests/toolbox/host/ToolboxAttributedTextHostTests.cpp)
  target_sources(LokaToolboxTextEditorTests PRIVATE ${_editor_host_sources})
  target_include_directories(LokaToolboxTextEditorTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_options(LokaToolboxTextEditorTests PRIVATE -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxTextEditorTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxTextEditorTests)
  set_target_properties(LokaToolboxTextEditorTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME testToolboxTextEditorClipOmission COMMAND LokaToolboxTextEditorTests clip-omission)
  add_test(NAME testToolboxTextEditorClipVisibleRefused COMMAND LokaToolboxTextEditorTests clip-visible-refused)
  foreach(_editor_debt scroll-to status clip unavailable node context-change bar-hide bar-acquire bar-suppress)
    add_test(NAME testToolboxTextEditorDebt_${_editor_debt} COMMAND LokaToolboxTextEditorTests debt-${_editor_debt})
  endforeach()
  add_test(NAME LokaToolboxTextEditorTests COMMAND LokaToolboxTextEditorTests)
  foreach(_paint_case project caret scroll unchanged)
    add_test(NAME testToolboxTextEditorPaint_${_paint_case} COMMAND LokaToolboxTextEditorTests paint-${_paint_case})
  endforeach()
  add_test(NAME testToolboxEditorLedgerCharacter COMMAND LokaToolboxTextEditorTests ledger-character)
  add_test(NAME testToolboxEditorLedgerRefusal COMMAND LokaToolboxTextEditorTests ledger-refusal)
  foreach(_bar_case creation geometry replay-retained replay-composition metrics terminal refusal placement port-idle gesture inactive clipped-hit bulk retained unused)
    add_test(NAME testToolboxEditorBar_${_bar_case} COMMAND LokaToolboxTextEditorTests bar-${_bar_case})
  endforeach()
  foreach(_scroll_case codes view admission repair noop)
    add_test(NAME testToolboxScrollKey_${_scroll_case} COMMAND LokaToolboxTextEditorTests scroll-${_scroll_case})
  endforeach()
  add_test(NAME testToolboxTextEditorScrollBar COMMAND LokaToolboxTextEditorTests scroll-bar)
  add_test(NAME testToolboxTextEditorShrinkRepaint COMMAND LokaToolboxTextEditorTests shrink-repaint)
  add_test(NAME testToolboxTextEditorKeyClassification COMMAND LokaToolboxTextEditorTests key-classification)
  add_test(NAME testToolboxTextEditorIgnoredKeys COMMAND LokaToolboxTextEditorTests ignored-keys)
  add_test(NAME testToolboxTextEditorIgnorePhases COMMAND LokaToolboxTextEditorTests ignore-phases)
  add_test(NAME testToolboxTextEditorForwardDelete COMMAND LokaToolboxTextEditorTests forward-delete)
  add_test(NAME testToolboxTextEditorFrameInset COMMAND LokaToolboxTextEditorTests frame-inset)
  add_test(NAME testToolboxTextEditorPreContextRequest COMMAND LokaToolboxTextEditorTests pre-context-request)
  add_test(NAME testToolboxTextEditorPreContextRefused COMMAND LokaToolboxTextEditorTests pre-context-refused)

  foreach(_capacity_flavor TE Unicode)
    add_executable(LokaToolbox${_capacity_flavor}CapacityTests tests/toolbox/host/ToolboxTextCapacityHostTests.cpp)
    target_include_directories(LokaToolbox${_capacity_flavor}CapacityTests PRIVATE tests apple/toolbox/src common)
    loka_enable_warnings(LokaToolbox${_capacity_flavor}CapacityTests)
    set_target_properties(LokaToolbox${_capacity_flavor}CapacityTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
    if(_capacity_flavor STREQUAL "Unicode")
      target_compile_definitions(LokaToolbox${_capacity_flavor}CapacityTests PRIVATE LOKA_TOOLBOX_UNICODE=1
        EXPECTED_LINES=65535 EXPECTED_BYTES=1073741823 EXPECTED_PROFILE_LINES=32768 EXPECTED_PROFILE_BYTES=4194304)
    else()
      target_compile_definitions(LokaToolbox${_capacity_flavor}CapacityTests PRIVATE
        EXPECTED_LINES=256 EXPECTED_BYTES=8192 EXPECTED_PROFILE_LINES=256 EXPECTED_PROFILE_BYTES=8192)
    endif()
    add_test(NAME testToolbox${_capacity_flavor}CapacityClamp COMMAND LokaToolbox${_capacity_flavor}CapacityTests)
  endforeach()

  add_executable(LokaToolboxUnicodeEditorTests tests/toolbox/host/ToolboxUnicodeEditorHostTests.cpp
    apple/toolbox/src/text/ToolboxEditWitness.cpp apple/toolbox/src/text/ToolboxTextStoreReading.cpp
    apple/toolbox/src/context/ToolboxDocumentViewContext.cpp apple/toolbox/src/text/ToolboxTextStoreView.cpp
    apple/toolbox/src/text/ToolboxTextParking.cpp
    tests/toolbox/host/ToolboxTextensionFake.cpp apple/toolbox/src/context/ToolboxUnicodeTextEditorContext.cpp
    ${_editor_host_sources})
  target_include_directories(LokaToolboxUnicodeEditorTests PRIVATE tests/toolbox/host tests/toolbox/host/unicode tests/toolbox/host/startup tests apple/toolbox/src)
  target_compile_options(LokaToolboxUnicodeEditorTests PRIVATE -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp -Wno-multichar)
  target_compile_definitions(LokaToolboxUnicodeEditorTests PRIVATE LOKA_HOST_DOCUMENT_PLACE LOKA_HOST_EDITOR_SCROLL LOKA_HOST_ZSTACK_UNITS LOKA_HOST_UNICODE_EDITOR LOKA_TOOLBOX_UNICODE=1)
  target_link_libraries(LokaToolboxUnicodeEditorTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxUnicodeEditorTests)
  set_target_properties(LokaToolboxUnicodeEditorTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME LokaToolboxUnicodeEditorTests COMMAND LokaToolboxUnicodeEditorTests)
  foreach(_unicode_body_pin
    testToolboxStoreTypingRun
    testToolboxStoreWitnessError
    testToolboxDocumentViewQualified
    testToolboxDocumentViewOtherSystem
    testToolboxDocumentViewOtherBuild
    testToolboxDocumentViewOtherFeatures
    testToolboxDocumentViewGestaltFailure
    testToolboxStoreFailedLookupRefusesView
    testToolboxStoreSameCountRecovery
    testToolboxStoreMovedCountRecovery
    testToolboxStoreAbsentWitnessReplacement
    testUnicodeEditorProjectionAtomicity
    testUnicodeEditorNewObjectProjection
    testUnicodeEditorReadBackRefusals
    testUnicodeEditorAcceptedEdits
    testUnicodeEditorSameCountReplacement
    testUnicodeEditorNoDiffKeepsCommitted
    testUnicodeEditorNormalization
    testUnicodeEditorNormalizationFailureCaret
    testUnicodeEditorRepairSelectionFailure
    testUnicodeEditorRepairRecovery
    testUnicodeEditorBufferLifetime
    testUnicodeEditorStaleRevision
    testUnicodeEditorCaretRequest
    testUnicodeEditorCopySelectAllKeepCommitted
    testUnicodeEditorUndo
    testUnicodeEditorPasteStartup
    testUnicodeEditorPasteResumeFailure
    testUnicodeEditorPastePrivate
    testUnicodeEditorCutFailure
    testUnicodeEditorPasteNormalization
    testUnicodeEditorOutsideDoor
    testUnicodeEditorServiceKeyCommit
    testUnicodeEditorServiceKeyNoDiff
    testUnicodeEditorServiceKeySameSize
    testUnicodeEditorServiceKeyRefusals
    testUnicodeEditorServiceKeyRouting
    testUnicodeEditorServiceKeyPredicate
    testUnicodeEditorServiceKeyDispatch
    testUnicodeEditorServiceKeyCompletion
    testUnicodeEditorPrepareApplyRecheck
    testUnicodeEditorCommandUnavailable
    testUnicodeEditorCapacity
    testUnicodeEditorByteDoorsUnreachable
    testUnicodeEditorChangedRowIdentity
    testUnicodeEditorEmptyBody
    testUnicodeEditorOwnerReplacement
    testUnicodeEditorPasteUnavailable
    testUnicodeEditorNormalizationFailureRepair
    testUnicodeEditorSnapshotCapacityRefusal
    testUnicodeEditorPreparationAtomicity
    testUnicodeEditorScrollKeysUseNativeDoor
  )
    add_test(NAME ${_unicode_body_pin} COMMAND LokaToolboxUnicodeEditorTests ${_unicode_body_pin})
  endforeach()

  add_executable(LokaToolboxPascalTextTests tests/toolbox/host/ToolboxPascalTextHostTests.cpp
    apple/toolbox/src/platform/ToolboxHfsName.cpp ${_editor_host_sources})
  target_include_directories(LokaToolboxPascalTextTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_options(LokaToolboxPascalTextTests PRIVATE -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxPascalTextTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxPascalTextTests)
  set_target_properties(LokaToolboxPascalTextTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  foreach(_pascal_case borrowing reference ascii-fields codec malformed truncation script failure hfs counted decode host-stubs)
    add_test(NAME testToolboxPascal_${_pascal_case} COMMAND LokaToolboxPascalTextTests ${_pascal_case})
  endforeach()


  add_executable(LokaToolboxMenuTests
    tests/toolbox/host/ToolboxMenuAttachmentHostTests.cpp
    common/app/MenuComposition.cpp # Exercise C++98 return copies with elision disabled.
    tests/TestingHooks.cpp
    apple/toolbox/src/ToolboxMenuAttachment.cpp
    apple/toolbox/src/platform/ToolboxPascalText.cpp
    apple/toolbox/src/platform/ToolboxUtf8Bytes.cpp
    apple/toolbox/src/platform/ToolboxMacRoman.cpp)
  target_include_directories(LokaToolboxMenuTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_definitions(LokaToolboxMenuTests PRIVATE LOKA_HOST_MENU_ATTACHMENT)
  target_compile_options(LokaToolboxMenuTests PRIVATE
    -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxMenuHost.hpp -Wno-multichar -fno-elide-constructors)
  target_link_libraries(LokaToolboxMenuTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxMenuTests)
  set_target_properties(LokaToolboxMenuTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME LokaToolboxMenuTests COMMAND LokaToolboxMenuTests)

  add_executable(LokaToolboxImageViewTests
    tests/toolbox/host/ToolboxImageViewHostTests.cpp
    apple/toolbox/src/context/ToolboxImageViewContext.cpp
    apple/toolbox/src/ToolboxPictAdmission.cpp
    apple/toolbox/src/ToolboxNativeImage.cpp ${_editor_host_sources})
  target_include_directories(LokaToolboxImageViewTests PRIVATE
    tests/toolbox/host tests apple/toolbox/src)
  target_compile_definitions(LokaToolboxImageViewTests PRIVATE LOKA_HOST_IMAGE_VIEW)
  target_compile_options(LokaToolboxImageViewTests PRIVATE
    -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxImageViewTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxImageViewTests)
  set_target_properties(LokaToolboxImageViewTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  foreach(_image_case paint-empty paint-no-state paint-handle-refused paint-valid paint-arrival paint-unsupported missing-context walk dirty ambient empty clip-change scroll pict-cover bytes-cover none no-image no-state diagonal refusal)
    add_test(NAME testToolboxImageView_${_image_case} COMMAND LokaToolboxImageViewTests ${_image_case})
  endforeach()

  # Refusal paths of the Toolbox picture -> Image allocations (#1064).
  add_executable(LokaToolboxNativeImageTests
    tests/toolbox/host/ToolboxNativeImageHostTests.cpp
    tests/TestingHooks.cpp
    apple/toolbox/src/ToolboxPictAdmission.cpp
    apple/toolbox/src/ToolboxNativeImage.cpp
    apple/toolbox/src/PictParser.cpp
    tests/toolbox/ToolboxButtonFollowHooks.cpp
    apple/toolbox/src/ToolboxOpenURL.cpp
    tests/toolbox/host/ToolboxInternetConfigUnavailable.cpp
    apple/toolbox/src/ToolboxPlatformContext.cpp
    apple/toolbox/src/ToolboxBusy.cpp)
  target_include_directories(LokaToolboxNativeImageTests PRIVATE tests/toolbox/host/image tests/toolbox/host tests apple/toolbox/src)
  target_compile_options(LokaToolboxNativeImageTests PRIVATE
    -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxImagePlatformHost.hpp)
  target_link_libraries(LokaToolboxNativeImageTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxNativeImageTests)
  set_target_properties(LokaToolboxNativeImageTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  foreach(_native_image_case
      testBorrowedPictureKeptOnNativeImageRefusal
      testBorrowedPictureKeptOnImageRecordRefusal
      testBorrowedPictureKeptOnControlBlockRefusal
      testBorrowedPictureKeptAfterLastImageCopy
      testPictBytesRefusalsReleaseEverything
      testImageDecodeRetainsOutputOwnedBlob
      testPictSnapshotKeepsOnlyFilledRange
      testImageDecodeRejectsEmptyAndOutsideRanges)
    add_test(NAME ${_native_image_case} COMMAND LokaToolboxNativeImageTests ${_native_image_case})
  endforeach()
  add_test(NAME testToolboxAppShutdownReleasesMenuBeforeAttachmentDestruction
    COMMAND LokaToolboxMenuTests testToolboxAppShutdownReleasesMenuBeforeAttachmentDestruction)

  # Reuse the image fixture with production dispatch for nested clip placement.
  get_target_property(_image_placement_sources LokaToolboxImageViewTests SOURCES)
  add_executable(LokaToolboxImagePlacementTests ${_image_placement_sources}
    apple/toolbox/src/ToolboxNodeDispatch.cpp)
  target_include_directories(LokaToolboxImagePlacementTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_definitions(LokaToolboxImagePlacementTests PRIVATE LOKA_HOST_IMAGE_VIEW LOKA_HOST_GAP_DISPATCH)
  target_compile_options(LokaToolboxImagePlacementTests PRIVATE -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxImagePlacementTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxImagePlacementTests)
  set_target_properties(LokaToolboxImagePlacementTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME testToolboxImageViewClipPlacement COMMAND LokaToolboxImagePlacementTests clip-placement)
  foreach(_admission_case admitted raw color empty snapshot cover)
    add_test(NAME testToolboxImageViewAdmission_${_admission_case}
      COMMAND LokaToolboxImagePlacementTests admission-${_admission_case})
  endforeach()

  add_executable(LokaToolboxControlTests tests/toolbox/host/ToolboxControlHostTests.cpp ${_editor_host_sources})
  target_include_directories(LokaToolboxControlTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_options(LokaToolboxControlTests PRIVATE -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxControlTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxControlTests)
  set_target_properties(LokaToolboxControlTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  foreach(_control_case app-page app-off-arrow app-cancel viewport-page viewport-off-arrow viewport-cancel viewport-refused
      native-hit setters lifetime clear ports te-movement)
    add_test(NAME testToolboxControl_${_control_case} COMMAND LokaToolboxControlTests ${_control_case})
  endforeach()

  add_executable(LokaToolboxFocusTests tests/toolbox/host/ToolboxFocusHostTests.cpp ${_editor_host_sources})
  target_compile_definitions(LokaToolboxFocusTests PRIVATE LOKA_HOST_DOCUMENT_PLACE)
  target_sources(LokaToolboxFocusTests PRIVATE
    apple/toolbox/src/context/ToolboxDocumentViewContext.cpp
    ${_toolbox_null_host_sources})
  target_include_directories(LokaToolboxFocusTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_options(LokaToolboxFocusTests PRIVATE -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxFocusTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxFocusTests)
  set_target_properties(LokaToolboxFocusTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  foreach(_edit_refusal retire verification conversion idle sync tab activate deactivate click navigate key)
    add_test(NAME testToolboxEditRefusal_${_edit_refusal} COMMAND LokaToolboxFocusTests edit-refusal-${_edit_refusal})
  endforeach()
  add_test(NAME LokaToolboxFocusTests COMMAND LokaToolboxFocusTests)
  foreach(_edit_case no-window full-edges translation overflow resize clip-only pool visible-readers
                     door-click door-key door-delete door-tab door-idle door-deactivate
                     door-activate door-sync door-rollback door-fast door-navigate editor-value)
    add_test(NAME testToolboxEdit_${_edit_case} COMMAND LokaToolboxFocusTests edit-${_edit_case})
  endforeach()
  foreach(_tab_case geometry landing eligibility fallback decoder editor)
    add_test(NAME testToolboxTab_${_tab_case} COMMAND LokaToolboxFocusTests tab-${_tab_case})
  endforeach()
  add_executable(LokaToolboxInputDoorTests tests/toolbox/host/ToolboxInputDoorHostTests.cpp ${_editor_host_sources})
  target_include_directories(LokaToolboxInputDoorTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_options(LokaToolboxInputDoorTests PRIVATE -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxInputDoorTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxInputDoorTests)
  set_target_properties(LokaToolboxInputDoorTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME LokaToolboxInputDoorTests COMMAND LokaToolboxInputDoorTests)
  add_test(NAME testToolboxPopupSelectionWriteUsesOwnerTracker
    COMMAND LokaToolboxInputDoorTests popup-owner-tracker)
  add_test(NAME testToolboxScrollBarWriteUsesOwnerTracker
    COMMAND LokaToolboxInputDoorTests scroll-owner-tracker)

  add_executable(LokaToolboxCellPaintTests tests/toolbox/host/ToolboxCellPaintHostTests.cpp
    apple/toolbox/src/debug/ToolboxSceneDebugStats.cpp
    apple/toolbox/src/context/ToolboxCellContext.cpp ${_editor_host_sources})
  target_include_directories(LokaToolboxCellPaintTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_definitions(LokaToolboxCellPaintTests PRIVATE LOKA_HOST_CELL_PAINT=1)
  target_compile_options(LokaToolboxCellPaintTests PRIVATE -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxCellPaintTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxCellPaintTests)
  set_target_properties(LokaToolboxCellPaintTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME LokaToolboxCellPaintTests COMMAND LokaToolboxCellPaintTests)

  add_executable(LokaToolboxPaintFoldTests tests/toolbox/host/ToolboxPaintFoldHostTests.cpp
    apple/toolbox/src/debug/ToolboxSceneDebugStats.cpp
    apple/toolbox/src/context/ToolboxCellContext.cpp ${_editor_host_sources})
  target_include_directories(LokaToolboxPaintFoldTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_definitions(LokaToolboxPaintFoldTests PRIVATE LOKA_HOST_CELL_PAINT=1)
  target_compile_options(LokaToolboxPaintFoldTests PRIVATE -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxPaintFoldTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxPaintFoldTests)
  set_target_properties(LokaToolboxPaintFoldTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME LokaToolboxPaintFoldTests COMMAND LokaToolboxPaintFoldTests)

  add_executable(LokaToolboxTwoByteKeyTests tests/toolbox/host/ToolboxTwoByteKeyHostTests.cpp)
  target_include_directories(LokaToolboxTwoByteKeyTests PRIVATE tests apple/toolbox/src)
  loka_enable_warnings(LokaToolboxTwoByteKeyTests)
  set_target_properties(LokaToolboxTwoByteKeyTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME LokaToolboxTwoByteKeyTests COMMAND LokaToolboxTwoByteKeyTests)

  add_executable(LokaToolboxCpuClassifyTests tests/toolbox/host/ToolboxCpuClassifyHostTests.cpp)
  target_include_directories(LokaToolboxCpuClassifyTests PRIVATE common tests apple/toolbox/src)
  loka_enable_warnings(LokaToolboxCpuClassifyTests)
  set_target_properties(LokaToolboxCpuClassifyTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME LokaToolboxCpuClassifyTests COMMAND LokaToolboxCpuClassifyTests)

  add_executable(LokaToolboxBlurKernelTests tests/toolbox/host/ToolboxBlurKernelHostTests.cpp apple/toolbox/src/ToolboxBlurKernel.cpp)
  target_include_directories(LokaToolboxBlurKernelTests PRIVATE common tests apple/toolbox/src)
  loka_enable_warnings(LokaToolboxBlurKernelTests)
  set_target_properties(LokaToolboxBlurKernelTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME LokaToolboxBlurKernelTests COMMAND LokaToolboxBlurKernelTests)

  add_executable(LokaToolboxControlWidthTests tests/toolbox/host/ToolboxControlWidthHostTests.cpp
    tests/toolbox/host/ToolboxRowSpacingHostTests.cpp
    apple/toolbox/src/context/ToolboxButtonContext.cpp
    apple/toolbox/src/context/ToolboxEditTextContext.cpp
    apple/toolbox/src/context/ToolboxPopupMenuContext.cpp ${_editor_host_sources})
  target_include_directories(LokaToolboxControlWidthTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_definitions(LokaToolboxControlWidthTests PRIVATE LOKA_HOST_CONTROL_WIDTH=1)
  target_compile_options(LokaToolboxControlWidthTests PRIVATE -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxControlWidthTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxControlWidthTests)
  set_target_properties(LokaToolboxControlWidthTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  foreach(_control_width_case borrowing single-line natural-image spacing-text-natural spacing-group spacing-caption-wins spacing-ribbon spacing-unaligned spacing-aligned spacing-column encoding-button encoding-popup encoding-text encoding-plain encoding-wrap encoding-ellipsis column-button column-edit column-popup natural row-title natural-title equal-title clipped-title)
    add_test(NAME testToolboxControlWidth_${_control_width_case} COMMAND LokaToolboxControlWidthTests ${_control_width_case})
  endforeach()

  add_executable(LokaToolboxControlOrderTests tests/toolbox/host/ToolboxControlOrderHostTests.cpp
    apple/toolbox/src/context/ToolboxScrollBarContext.cpp
    apple/toolbox/src/context/ToolboxCellContext.cpp
    apple/toolbox/src/context/ToolboxButtonContext.cpp
    apple/toolbox/src/context/ToolboxEditTextContext.cpp
    apple/toolbox/src/context/ToolboxPopupMenuContext.cpp ${_editor_host_sources})
  target_include_directories(LokaToolboxControlOrderTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_definitions(LokaToolboxControlOrderTests PRIVATE LOKA_HOST_CONTROL_WIDTH=1 LOKA_HOST_CELL_PAINT=1 LOKA_HOST_CONTROL_ORDER=1)
  target_compile_options(LokaToolboxControlOrderTests PRIVATE -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxControlOrderTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxControlOrderTests)
  set_target_properties(LokaToolboxControlOrderTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  foreach(_order_case LinkPress FullControlButton FullControlScrollButton FullControlScrollBar FullControlEdgeButton FullControlDischargeShrinkCorner FullControlDischargePartial ButtonHiddenMove ButtonCreatedPaintsOnce ButtonMoveWithoutErasedPass PressDoor ParkedNativeButton RetainedPropsReconcileDoesNotPaint ButtonDrawnAtCompositionPosition ButtonRefusedLabelDrawsInstalledControl ViewportBarsDrawnByRenderScrollView CompositionReplayDrawsControlsInWalk ScrollBarDrawnAtRender)
    add_test(NAME testToolbox${_order_case} COMMAND LokaToolboxControlOrderTests ${_order_case})
  endforeach()

  foreach(_follow NoScratch Face Gate Closed Up Down Edge Below Disabled Proof Horizontal Translation OldClip NewClip Domain Preserve Hidden NativeRect Label Hilite Transient Collection)
    add_test(NAME testToolboxButtonFollow${_follow} COMMAND LokaToolboxControlOrderTests Follow${_follow})
  endforeach()
  foreach(_door Button Bar Replay Draw)
    foreach(_clip Normal Empty Refused)
      add_test(NAME testToolboxNativeDoor${_door}${_clip}
        COMMAND LokaToolboxControlOrderTests NativeDoor${_door}${_clip})
    endforeach()
  endforeach()

  add_executable(LokaToolboxZStackUnitTests tests/toolbox/host/ToolboxZStackUnitHostTests.cpp
    apple/toolbox/src/ToolboxNodeDispatch.cpp
    apple/toolbox/src/context/ToolboxScrollBarContext.cpp
    apple/toolbox/src/context/ToolboxCellContext.cpp
    apple/toolbox/src/context/ToolboxButtonContext.cpp
    apple/toolbox/src/context/ToolboxEditTextContext.cpp
    apple/toolbox/src/context/ToolboxPopupMenuContext.cpp ${_editor_host_sources})
  target_include_directories(LokaToolboxZStackUnitTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_definitions(LokaToolboxZStackUnitTests PRIVATE LOKA_HOST_CONTROL_WIDTH=1 LOKA_HOST_CELL_PAINT=1 LOKA_HOST_CONTROL_ORDER=1 LOKA_HOST_GAP_DISPATCH=1 LOKA_HOST_EDITOR_SCROLL=1 LOKA_HOST_ZSTACK_UNITS=1)
  target_compile_options(LokaToolboxZStackUnitTests PRIVATE -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxZStackUnitTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxZStackUnitTests)
  set_target_properties(LokaToolboxZStackUnitTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  foreach(_order_case ImageLayoutFlush CompositedImageLayoutFlush PreservedLateEnabled CopyPreserved BandPolicyFacts BandPolicyBorrow ForegroundTreatments ForegroundArithmetic LiveIneligible CopySealedOne CopySealedFour CopySealedFive SealedRepairBudget CopyOversizedCorner ViewportBarRepair CopyPaintRefusal CopyGrowFailure RepairBudget ButtonRepairRequest CopySuccess CopyAllocation CopyVisibility CopyExposedRecovery CopyClipFailure CopyUpdate RegionEvidence ResumeViewportBandRevisit ResumeColumnRepair ResumeBandRevisit ResumeSiblingShortRange ResumeSiblingPaint ResumeTextClear ResumeTextProjection ResumeBaseDetach ResumeAttributedMissing ResumeAttributedFailure ResumeAttributedProps ResumeButtonNull ResumeTextEdge ResumeEnclosing ResumePortAbsent ResumePortResize ResumeCertificateABC ResumeShow PaintGroundFrozen PaintGroundLive PaintForeground PaintConstructorRegion PaintShellGrow PaintShellDirtyDirect PaintShellDirtyNested PaintEligibility PaintNullRoot PaintResetRoot PaintOversizedPort PaintCaptureFrozen PaintCaptureLive NativePlacement PresentReasons PresentMove PresentForeground PresentUpdateDamage PresentFlushDamage PresentReset PresentOrder ViewportInputReason ViewportInputFollowUp PresentRefusedVisit PresentSiblingViewport PresentLatePublication PresentContentInputs PresentUnsupportedKind PresentContainerInputNotCounted PresentCardBandPhase PresentClipBoxRefused ClipFrameProjection BandGeometry BandLifetime BandDelivery BandSelection StaticNoRequests StaticRefusedReplay StaticCopyFailure PresentViewportReentry PresentHiddenViewport PresentUnitDeparted PresentBatchFence PresentBatchSummary PresentRectAttempts PresentWalkRect PresentRenderReentry PresentLayoutReentry PresentOutsideText PresentOutsideEdit PresentOutsideBox PresentOutsideUnit PresentOutsideGround PresentUnitComparison PresentBatchRequests PresentBatchMaterialization FlushFirstCapture StaticOpportunities ErasedAdmissionMatrix StaticFirstUnit StaticAdmission StaticExternalDraw StaticFailure StaticIneligible StaticMissingRow StaticChangedRect StaticChangedGround StaticAbortedLayout FrostErasedPassAdmission HeightOnlyBoxUnit WidthOnlyBoxDispatch TextDirtyClipStaysBelowUnit IdleRepairOnlyToggledOverlaps LaterChildGetsUnitRow UnitErasesGroundBeforeChild UnitClipsChild RefusedChildHasNoRowAndNoRender NestedZStackInUnitLaysOutNothing ScrollViewRefusedInsideUnit UnitInsideViewportRowIsProjected DirtyTouchingUnitTakesCompositionReplay LedgerRebuiltEachPass UnitFrameInheritsParentClip RetiredGroundHideSuppressed)
    add_test(NAME testToolbox${_order_case} COMMAND LokaToolboxZStackUnitTests ${_order_case})
  endforeach()

  # Clip paint pins use production dispatch, render, hit recorders and QuickDraw host calls.
  foreach(_refusal_case EditOffscreen EditVisibleRefused ClipEmpty ClipPlacement ClipMissing ClipRegion ClipGuard ScrollMissing ScrollPersistent ScrollRegion UnitOmitted UnitLayoutRefused UnitRegion UnitCopyLive UnitCopyFrozen UnitDeviceLive UnitDeviceFrozen UnitAbsentLive DefaultNode Formatter ViewportVerticalAcquire ViewportHorizontalAcquire ViewportVerticalMove ViewportHorizontalMove TailButton TailBar EnabledButton EnabledBar RetiredButton DirtyCell DirtySurface TextHitConversion TextHitRegion UnitHairlineLive UnitFrostLive LayoutParent LayoutChild LayoutRight ControlButtonAcquire ControlButtonEnsure ControlButtonProps ControlStandaloneMissing ControlStandaloneAcquire ControlStandaloneSuppress ControlViewportHide ControlViewportRequest ControlPopupMissing LayoutProjection)
    add_test(NAME testToolboxRefusal${_refusal_case} COMMAND LokaToolboxZStackUnitTests Refusal${_refusal_case})
  endforeach()
  get_target_property(_clip_paint_sources LokaToolboxZStackUnitTests SOURCES)
  list(REMOVE_ITEM _clip_paint_sources tests/toolbox/host/ToolboxZStackUnitHostTests.cpp)
  # Reuse the ScrollView Scene fixture with the real hit registration arm.
  add_executable(LokaToolboxScrollInputTests tests/toolbox/host/ToolboxScrollRequestHostTests.cpp
    apple/toolbox/src/ToolboxHitLedger.cpp ${_clip_paint_sources})
  target_include_directories(LokaToolboxScrollInputTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_definitions(LokaToolboxScrollInputTests PRIVATE LOKA_HOST_CONTROL_WIDTH=1 LOKA_HOST_CELL_PAINT=1
    LOKA_HOST_CONTROL_ORDER=1 LOKA_HOST_GAP_DISPATCH=1 LOKA_HOST_EDITOR_SCROLL=1 LOKA_HOST_CLIP_PAINT=1
    LOKA_HOST_CLIP_ALLOCATIONS=1)
  target_compile_options(LokaToolboxScrollInputTests PRIVATE
    -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxScrollInputTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxScrollInputTests)
  set_target_properties(LokaToolboxScrollInputTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME testToolboxScrollInputNextFlush1513 COMMAND LokaToolboxScrollInputTests input-next-flush)

  add_executable(LokaToolboxClipPaintTests tests/toolbox/host/ToolboxClipPaintHostTests.cpp
    apple/toolbox/src/ToolboxHitLedger.cpp ${_clip_paint_sources})
  target_include_directories(LokaToolboxClipPaintTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_definitions(LokaToolboxClipPaintTests PRIVATE LOKA_HOST_CONTROL_WIDTH=1 LOKA_HOST_CELL_PAINT=1
    LOKA_HOST_CONTROL_ORDER=1 LOKA_HOST_GAP_DISPATCH=1 LOKA_HOST_EDITOR_SCROLL=1 LOKA_HOST_CLIP_PAINT=1
    LOKA_HOST_CLIP_ALLOCATIONS=1)
  target_compile_options(LokaToolboxClipPaintTests PRIVATE -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxClipPaintTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxClipPaintTests)
  set_target_properties(LokaToolboxClipPaintTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  foreach(_clip_case edit-key-overlap edit-click-overlap empty-control multi-two multi-four shrink-none shrink-clip shrink-refused shrink-frame box card unflagged nested overflow dirty scrolled viewport unit ribbon hits region push none-context none-placement)
    add_test(NAME testToolboxClipPaint_${_clip_case} COMMAND LokaToolboxClipPaintTests ${_clip_case})
  endforeach()

  add_executable(LokaToolboxPressStoreTests tests/toolbox/host/ToolboxPressRowsMechanism.cpp
    apple/toolbox/src/ToolboxHitLedger.cpp ${_clip_paint_sources})
  target_include_directories(LokaToolboxPressStoreTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  get_target_property(_press_rows_defines LokaToolboxClipPaintTests COMPILE_DEFINITIONS)
  target_compile_definitions(LokaToolboxPressStoreTests PRIVATE ${_press_rows_defines})
  target_compile_options(LokaToolboxPressStoreTests PRIVATE -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxPressStoreTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxPressStoreTests)
  set_target_properties(LokaToolboxPressStoreTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME testToolboxPressStoreMechanism COMMAND LokaToolboxPressStoreTests)

  add_executable(LokaToolboxPressRowsTests tests/toolbox/host/ToolboxPressRowsCharacterization.cpp
    apple/toolbox/src/ToolboxHitLedger.cpp ${_clip_paint_sources})
  target_include_directories(LokaToolboxPressRowsTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  get_target_property(_press_rows_defines LokaToolboxClipPaintTests COMPILE_DEFINITIONS)
  target_compile_definitions(LokaToolboxPressRowsTests PRIVATE ${_press_rows_defines})
  target_compile_options(LokaToolboxPressRowsTests PRIVATE -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxPressRowsTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxPressRowsTests)
  set_target_properties(LokaToolboxPressRowsTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  foreach(_rows_case record retire release popup sweep)
    add_test(NAME testToolboxPressRows_${_rows_case} COMMAND LokaToolboxPressRowsTests ${_rows_case})
  endforeach()

  foreach(_debt_case text-debt-projection text-debt-layout text-debt-measure text-debt-lines button-debt-stale button-debt-missing button-debt-suppress cell-debt-conversion popup-debt-conversion edit-debt-missing edit-debt-acquire edit-debt-stale)
    add_test(NAME testToolboxPartialPaint_${_debt_case} COMMAND LokaToolboxPartialPaintTests ${_debt_case})
  endforeach()
  add_executable(LokaToolboxPartialPaintTests tests/toolbox/host/ToolboxPartialPaintHostTests.cpp
    apple/toolbox/src/context/ToolboxCellContext.cpp
    apple/toolbox/src/context/ToolboxButtonContext.cpp
    apple/toolbox/src/context/ToolboxEditTextContext.cpp
    apple/toolbox/src/context/ToolboxPopupMenuContext.cpp ${_editor_host_sources})
  target_include_directories(LokaToolboxPartialPaintTests PRIVATE tests/toolbox/host tests apple/toolbox/src)
  target_compile_definitions(LokaToolboxPartialPaintTests PRIVATE LOKA_HOST_CONTROL_WIDTH=1 LOKA_HOST_CELL_PAINT=1)
  target_compile_options(LokaToolboxPartialPaintTests PRIVATE -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
  target_link_libraries(LokaToolboxPartialPaintTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaToolboxPartialPaintTests)
  set_target_properties(LokaToolboxPartialPaintTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME testToolboxEdit_fallback-frame COMMAND LokaToolboxPartialPaintTests edit-fallback-frame)
  add_test(NAME testToolboxPlainInk COMMAND LokaToolboxPartialPaintTests text-ink)
  foreach(_partial_paint_case button-conversion cell-encoding cell text text-repaint button button-repaint popup popup-repaint attributed edit edit-refused)
    add_test(NAME testToolboxPartialPaint_${_partial_paint_case} COMMAND LokaToolboxPartialPaintTests ${_partial_paint_case})
  endforeach()

  add_test(NAME testToolboxParkedEditorPress COMMAND LokaToolboxTextEditorTests parked-press)
  add_test(NAME testToolboxParkedEditorKeys COMMAND LokaToolboxTextEditorTests parked-keys)
  add_test(NAME testToolboxEditorBarDrawnAtRender COMMAND LokaToolboxTextEditorTests render-bar)

  foreach(_editor_request_case input-door request report project input clear epilogue refuse clamp
      take-edit report-edit detach rebind nested retry endless five-reposts
      trace reply-clamp reply-stale empty-settle take-refused-edit reply-edit scroll-cleanup retire-render retire-key retire-click retire-paste refused-report)
    add_test(NAME testToolboxEditorRequest_${_editor_request_case}
      COMMAND LokaToolboxTextEditorTests ${_editor_request_case})
  endforeach()

  # Production GDI table with deterministic host calls; native HWND pins remain in LokaTestsWin32.
  add_executable(LokaWin32AttributedTextHostTests
    tests/win32/host/Win32AttributedTextHostTests.cpp
    tests/TestingHooks.cpp
    win32/src/context/Win32AttributedTextTable.cpp
    win32/src/context/Win32LinkPress.cpp)
  target_include_directories(LokaWin32AttributedTextHostTests PRIVATE tests/win32/host tests win32/src)
  target_compile_options(LokaWin32AttributedTextHostTests PRIVATE
    -include ${PROJECT_SOURCE_DIR}/tests/win32/host/Win32TextHost.hpp)
  target_link_libraries(LokaWin32AttributedTextHostTests PRIVATE LokaCommonTesting)
  loka_enable_warnings(LokaWin32AttributedTextHostTests)
  set_target_properties(LokaWin32AttributedTextHostTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  add_test(NAME testWin32TextHeightHost COMMAND LokaWin32AttributedTextHostTests text-height)
  add_test(NAME LokaWin32AttributedTextHostTests COMMAND LokaWin32AttributedTextHostTests)

  # Isolated S1 pool simulation: deny Source and count global new during reclaim.
  add_executable(LokaReclaimGaugePins tests/ReclaimGaugeMain.cpp tests/ReclaimScratchTests.cpp)
  loka_enable_warnings(LokaReclaimGaugePins)
  target_include_directories(LokaReclaimGaugePins PRIVATE tests)
  target_compile_definitions(LokaReclaimGaugePins PRIVATE TEST_BUILD LOKA_RECLAIM_GAUGE_PIN)
  set_target_properties(LokaReclaimGaugePins PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
  target_link_libraries(LokaReclaimGaugePins PRIVATE LokaCommonTesting)
  add_test(NAME LokaReclaimGaugePins COMMAND LokaReclaimGaugePins)

  # Host-command regression fixture. This is the production lrpc entry point,
  # built only into the native test graph so command tests exercise the real
  # create/write/cleanup/rename path rather than a duplicated file helper.
  add_executable(LokaLrpcTestTool
    ${PROJECT_SOURCE_DIR}/tools/lrpc/main.cpp
    ${PROJECT_SOURCE_DIR}/tools/lrpc/HostFile.cpp
    ${PROJECT_SOURCE_DIR}/tools/lrpc/LrpkStager.cpp
    ${PROJECT_SOURCE_DIR}/tools/lrpc/PackManifest.cpp
    ${PROJECT_SOURCE_DIR}/tools/lrpc/PictureCatalogHeader.cpp
    ${PROJECT_SOURCE_DIR}/tools/lrpc/ResourceHeader.cpp
    ${PROJECT_SOURCE_DIR}/tools/lrpc/LrpkWriter.cpp
    ${PROJECT_SOURCE_DIR}/tools/lrpc/Utf8Path.cpp
  )
  loka_enable_warnings(LokaLrpcTestTool)
  target_include_directories(LokaLrpcTestTool PRIVATE
    ${PROJECT_SOURCE_DIR}/common
    ${PROJECT_SOURCE_DIR}/tools
  )
  set_target_properties(LokaLrpcTestTool PROPERTIES
    CXX_STANDARD 98
    CXX_STANDARD_REQUIRED YES
  )
  target_compile_definitions(LokaLrpcTestTool PRIVATE
    LOKA_LRPC_TESTING=1
  )

  function(loka_add_registered_test test_line target)
    string(REGEX REPLACE
      "^[ \t]*LOKA_TEST\\(([A-Za-z_][A-Za-z0-9_:]*)\\)[ \t]*$"
      "\\1" _loka_test_name "${test_line}")
    string(REGEX REPLACE "[^A-Za-z0-9_.-]" "_"
      _loka_test_work_name "${_loka_test_name}")
    set(_loka_test_work_dir
      "${CMAKE_CURRENT_BINARY_DIR}/test-work/${_loka_test_work_name}")
    file(MAKE_DIRECTORY "${_loka_test_work_dir}")
    add_test(NAME "${_loka_test_name}"
      COMMAND "$<TARGET_FILE:${target}>" "${_loka_test_name}")
    set_tests_properties("${_loka_test_name}" PROPERTIES
      WORKING_DIRECTORY "${_loka_test_work_dir}")
    if(_loka_test_name MATCHES "^testExpectedRed")
      set_tests_properties("${_loka_test_name}" PROPERTIES
        LABELS "expected-red" SKIP_RETURN_CODE 77)
    endif()
  endfunction()

  # Runs a whole binary with no arguments, in its own directory under
  # test-work/ like the per-test entries of loka_add_registered_test above.
  function(loka_add_whole_binary_test test_name target)
    set(_loka_test_work_dir
      "${CMAKE_CURRENT_BINARY_DIR}/test-work/${test_name}")
    file(MAKE_DIRECTORY "${_loka_test_work_dir}")
    add_test(NAME "${test_name}"
      COMMAND "$<TARGET_FILE:${target}>")
    set_tests_properties("${test_name}" PROPERTIES
      WORKING_DIRECTORY "${_loka_test_work_dir}")
  endfunction()

  if(NOT WIN32)
    add_test(NAME scriptMameDebugLaunch
      COMMAND bash ${PROJECT_SOURCE_DIR}/tests/scripts/MameDebugLaunchTest.sh)
    add_test(NAME scriptMameRunLaunch
      COMMAND bash ${PROJECT_SOURCE_DIR}/tests/scripts/MameRunLaunchTest.sh)
    add_test(NAME scriptToolboxStandaloneRunner
      COMMAND bash ${PROJECT_SOURCE_DIR}/tests/scripts/ToolboxStandaloneRunnerTest.sh)
    add_test(NAME scriptRetro68Environment
      COMMAND bash ${PROJECT_SOURCE_DIR}/tests/scripts/Retro68EnvironmentTest.sh)
    add_test(NAME scriptRetro68ToolchainFlavor
      COMMAND bash ${PROJECT_SOURCE_DIR}/tests/scripts/Retro68ToolchainFlavorTest.sh)
    get_target_property(_measurement_host_sources LokaToolboxScrollRequestTests SOURCES)
    list(REMOVE_ITEM _measurement_host_sources tests/toolbox/host/ToolboxScrollRequestHostTests.cpp)
    add_executable(LokaToolbarMeasurementTests tests/toolbox/host/ToolbarMeasurementTests.cpp ${_measurement_host_sources})
    target_include_directories(LokaToolbarMeasurementTests PRIVATE
      apple/toolbox/src tests/toolbox/src tests tests/toolbox/host)
    target_link_libraries(LokaToolbarMeasurementTests PRIVATE LokaCommonTesting)
    target_compile_definitions(LokaToolbarMeasurementTests PRIVATE TEST_BUILD LOKA_HOST_GAP_DISPATCH LOKA_HOST_CLIP_ALLOCATIONS)
    target_compile_options(LokaToolbarMeasurementTests PRIVATE -UNDEBUG -fno-exceptions
      -include ${PROJECT_SOURCE_DIR}/tests/toolbox/host/ToolboxHost.hpp)
    set_target_properties(LokaToolbarMeasurementTests PROPERTIES CXX_STANDARD 98 CXX_STANDARD_REQUIRED YES)
    loka_enable_warnings(LokaToolbarMeasurementTests)
    add_test(NAME toolbarMeasurement COMMAND LokaToolbarMeasurementTests)
    add_test(NAME toolbarMeasurementWiring
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/toolbox/host/CheckToolbarMeasurement.py)
    add_test(NAME scriptWebFileAssets COMMAND bash ${PROJECT_SOURCE_DIR}/tests/scripts/WebFileAssetsTest.sh)
    set_tests_properties(scriptWebFileAssets PROPERTIES SKIP_REGULAR_EXPRESSION "\\[skip\\]")
    add_test(NAME scriptWebOutsideApp COMMAND bash ${PROJECT_SOURCE_DIR}/tests/scripts/WebOutsideAppTest.sh)
    set_tests_properties(scriptWebOutsideApp PROPERTIES SKIP_RETURN_CODE 77)
    add_test(NAME scriptWebAppCatalog
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/WebAppCatalogTest.py)
    add_test(NAME scriptWebAppCatalogIntegration
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/WebAppCatalogIntegrationTest.py)
    set_tests_properties(scriptWebAppCatalogIntegration PROPERTIES
      SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
    add_test(NAME scriptCiPaths
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/CiPathsTest.py)
    add_test(NAME scriptRetro68SizeReport
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/Retro68SizeReportTest.py)
    add_test(NAME scriptRetro68SizeBankRefresh
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/Retro68SizeBankRefreshTest.py)
    add_test(NAME scriptPngCropSelftest
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scenarios/pngtool.py selftest)
    add_test(NAME scriptScenarioTools
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/ScenarioToolsTest.py)
    add_test(NAME scriptNativeBuildPicker
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/NativeBuildPickerTest.py)
    add_test(NAME scriptReleaseAssembler
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/ReleaseAssemblerTest.py)
    add_test(NAME scriptWin32RemoteStage
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/Win32RemoteStageTest.py)
    add_test(NAME scriptWin32RemoteStagePowerShell
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/Win32RemoteStagePowerShellTest.py)
    add_test(NAME scriptPresentationStage
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/PresentationStageTest.py)
    add_test(NAME scriptMacOSStandaloneAuditVerifier
      COMMAND python3
        ${PROJECT_SOURCE_DIR}/tests/scripts/MacOSStandaloneAuditVerifierTest.py)
    add_test(NAME scriptToolboxStandaloneStage
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/ToolboxStandaloneStageTest.py)
    add_test(NAME scriptMacOSRigProtocol
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/MacOSRigProtocolTest.py)
    add_test(NAME scriptLokaRig
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/LokaRigTest.py)
    add_test(NAME scriptToolboxPresentationRail
      COMMAND bash ${PROJECT_SOURCE_DIR}/tests/scripts/ToolboxPresentationRailTest.sh)
    add_test(NAME scriptToolboxScenarioRunner
      COMMAND bash ${PROJECT_SOURCE_DIR}/tests/scripts/ToolboxScenarioRunnerTest.sh)
    add_test(NAME scriptToolboxStandaloneAuditVerifier
      COMMAND bash ${PROJECT_SOURCE_DIR}/tests/scripts/ToolboxStandaloneAuditVerifierTest.sh)
    add_test(NAME scriptSourceTreeStamp
      COMMAND bash ${PROJECT_SOURCE_DIR}/tests/scripts/SourceTreeStampTest.sh)
    add_test(NAME scriptMacOSScenarioRunner
      COMMAND bash ${PROJECT_SOURCE_DIR}/tests/scripts/MacOSScenarioRunnerTest.sh)
    add_test(NAME scriptBuild104Guard
      COMMAND bash ${PROJECT_SOURCE_DIR}/tests/scripts/Build104GuardTest.sh)
    add_test(NAME scriptMacOSBuildTargets
      COMMAND bash ${PROJECT_SOURCE_DIR}/tests/scripts/MacOSBuildTargetsTest.sh)
    add_test(NAME scriptMacOSStandaloneUb1Release
      COMMAND bash
        ${PROJECT_SOURCE_DIR}/tests/scripts/MacOSStandaloneUb1ReleaseTest.sh)
    add_test(NAME scriptMacOSStandaloneUb2Release
      COMMAND bash
        ${PROJECT_SOURCE_DIR}/tests/scripts/MacOSStandaloneUb2ReleaseTest.sh)
    add_test(NAME scriptPmonSpriteGenerator
      COMMAND python3
        ${PROJECT_SOURCE_DIR}/tests/scripts/PmonSpriteGeneratorTest.py)
    add_test(NAME scriptLrpcStageWriteFailure
      COMMAND python3
        ${PROJECT_SOURCE_DIR}/tests/scripts/LrpcStageWriteFailureTest.py
        $<TARGET_FILE:LokaLrpcTestTool>
        ${PROJECT_SOURCE_DIR}/example/ScrapbookUI/ASSETS.LRP)
    add_test(NAME scriptPicturePackBuild
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/PicturePackBuildTest.py
        ${PROJECT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}/picture-pack-build)
    add_test(NAME scriptModernPicturePackDrift
      COMMAND bash ${PROJECT_SOURCE_DIR}/tests/picture-pack/check-drift.sh
        $<TARGET_FILE:LokaLrpcTestTool>)
    add_test(NAME scriptLrpcResourceHeader
      COMMAND python3
        ${PROJECT_SOURCE_DIR}/tests/scripts/LrpcResourceHeaderTest.py
        $<TARGET_FILE:LokaLrpcTestTool> ${CMAKE_CXX_COMPILER})

    if(LOKA_MAME_SCENARIOS)
      file(STRINGS
        ${PROJECT_SOURCE_DIR}/tests/scenarios/scenarios.txt
        _loka_mame_scenarios
        REGEX "^[a-z0-9][a-z0-9-]* [a-z0-9][a-z0-9-]*$")
      foreach(_loka_mame_entry IN LISTS _loka_mame_scenarios)
        string(REGEX REPLACE "^([^ ]+) ([^ ]+)$" "\\1"
          _loka_mame_example "${_loka_mame_entry}")
        string(REGEX REPLACE "^([^ ]+) ([^ ]+)$" "\\2"
          _loka_mame_scenario "${_loka_mame_entry}")
        add_test(NAME "mameScenario-${_loka_mame_example}-${_loka_mame_scenario}"
          COMMAND bash ${PROJECT_SOURCE_DIR}/tests/toolbox/run-scenario.sh
            "${_loka_mame_example}" "${_loka_mame_scenario}")
        set_tests_properties("mameScenario-${_loka_mame_example}-${_loka_mame_scenario}"
          PROPERTIES LABELS "mame")
      endforeach()

      # The watchpoint legs share the fixed build/mame-debug staging area of
      # scripts/mame-debug.sh, so they must not run concurrently.
      foreach(_loka_wpset_mode clean control)
        add_test(NAME "mameScenarioWpset-${_loka_wpset_mode}"
          COMMAND bash ${PROJECT_SOURCE_DIR}/tests/toolbox/run-wpset.sh
            "${_loka_wpset_mode}")
        set_tests_properties("mameScenarioWpset-${_loka_wpset_mode}"
          PROPERTIES LABELS "mame" RUN_SERIAL TRUE)
      endforeach()
    endif()
  endif()

  # The registries are configure inputs: editing a LOKA_TEST line must
  # regenerate CTestTestfile.cmake, not just rebuild the runner binaries.
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${PROJECT_SOURCE_DIR}/tests/ContractTestRegistry.inc
    ${PROJECT_SOURCE_DIR}/tests/ScenarioTestRegistry.inc
    ${PROJECT_SOURCE_DIR}/tests/scenarios/scenarios.txt
  )

  file(STRINGS ${PROJECT_SOURCE_DIR}/tests/ContractTestRegistry.inc
    _loka_contract_test_lines
    REGEX "^[ \t]*(LOKA_TEST\\([A-Za-z_][A-Za-z0-9_:]*\\)|LOKA_SCENARIO_TESTS_HERE\\(\\))[ \t]*$")
  file(STRINGS ${PROJECT_SOURCE_DIR}/tests/ScenarioTestRegistry.inc
    _loka_scenario_test_lines
    REGEX "^[ \t]*LOKA_TEST\\([A-Za-z_][A-Za-z0-9_:]*\\)[ \t]*$")

  foreach(_loka_contract_test_line IN LISTS _loka_contract_test_lines)
    if(_loka_contract_test_line MATCHES "LOKA_SCENARIO_TESTS_HERE")
      foreach(_loka_scenario_test_line IN LISTS _loka_scenario_test_lines)
        loka_add_registered_test("${_loka_scenario_test_line}" LokaScenarioTests)
      endforeach()
    else()
      loka_add_registered_test("${_loka_contract_test_line}" LokaContractTests)
    endif()
  endforeach()

  # The pin binary runs whole (single scenario), matching the per-test
  # working-directory convention of the registered suites.
  loka_add_whole_binary_test(testZeroAllocationPin LokaAllocPinTests)
  if(NOT CMAKE_CROSSCOMPILING)
    add_test(NAME testDocumentMarkdownArguments
      COMMAND python3 ${PROJECT_SOURCE_DIR}/tests/scripts/DocumentMarkdownArgumentsTest.py
        $<TARGET_FILE:LokaContractTests>)
  endif()

  # One-process runs (#922). The per-test entries above give every test a
  # fresh process. With no arguments a runner executes every test it
  # registers in one process, which is how ctest runs the macOS and Win32
  # test executables. State that outlives its test, or a check that holds
  # only in a fresh process, can fail here while every per-test entry passes.
  loka_add_whole_binary_test(oneProcessContractRunner LokaContractTests)
  loka_add_whole_binary_test(oneProcessScenarioRunner LokaScenarioTests)
endif()

if(LOKA_BUILD_SMIRKYCARD)
  enable_language(C)
  add_subdirectory(example/SmirkyCard)
  # The standalone release presets turn SmirkyCard on and stage it beside the loops.
  if(WIN32 AND TARGET LokaStandaloneLoopWin32All)
    add_dependencies(LokaStandaloneLoopWin32All LokaSmirkyCardWin32)
  endif()
endif()

# Pin the target-local warning contract after every platform/example target
# has been declared. New Loka targets must opt in explicitly.
if(TARGET LokaCommonTesting)
  add_subdirectory(web)
endif()
loka_verify_warning_floor()
