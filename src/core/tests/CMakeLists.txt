set(sources
    main.cpp
    TestBatchMemoryPlan.cpp
    TestComicArchive.cpp
    TestContentBoxFinder.cpp
    TestContentSpanFinder.cpp
    TestDeskewParams.cpp
    TestDeskewFrame.cpp
    TestDeviationProvider.cpp
    TestFormatFileSize.cpp
    TestObliqueFinder.cpp
    TestImageId.cpp
    TestKeyNameTranslator.cpp
    TestMargins.cpp
    TestOutputCacheSignature.cpp
    TestPageId.cpp
    TestEnglishPlurals.cpp
    TestPageProblems.cpp
    TestProjectFilePaths.cpp
    TestProjectInfoLogic.cpp
    TestProjectLoadReport.cpp
    TestPageRange.cpp
    TestPageSequence.cpp
    TestPdfTiffLimits.cpp
    TestPictureReadability.cpp
    TestProjectRoundTrip.cpp
    TestRelinking.cpp
    TestSafeFileWrites.cpp
    TestTextureFailurePlan.cpp
    TestSelectContentApply.cpp
    TestSmartFilenameOrdering.cpp
    TestUnits.cpp)

add_executable(core_tests ${sources})
target_link_libraries(
    core_tests
    PRIVATE core dewarping Boost::unit_test_framework ${EXTRA_LIBS})

add_test(NAME core_tests COMMAND core_tests --log_level=message)
# TestEnglishPlurals checks that every "%n" text of the sources has English plural forms.
target_compile_definitions(core_tests PRIVATE STA_SOURCE_DIR="${CMAKE_SOURCE_DIR}/src")
