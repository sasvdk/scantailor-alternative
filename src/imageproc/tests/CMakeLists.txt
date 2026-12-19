set(sources
    main.cpp
    TestBinaryImage.cpp TestReduceThreshold.cpp
    TestSlicedHistogram.cpp
    TestConnCompEraser.cpp TestConnCompEraserExt.cpp
    TestDpi.cpp
    TestGrayscale.cpp
    TestFillCoverage.cpp
    TestLevelStatistics.cpp
    TestRasterOp.cpp TestShear.cpp
    TestOrthogonalRotation.cpp
    TestSkewFinder.cpp
    TestScale.cpp
    TestTransform.cpp
    TestMorphology.cpp
    TestBinarize.cpp
    TestPolygonRasterizer.cpp
    TestPolygonUtils.cpp
    TestSeedFill.cpp
    TestSEDM.cpp
    TestStripDistance.cpp
    TestRastLineFinder.cpp
    TestContrastCurve.cpp
    Utils.cpp Utils.h)

remove_definitions(-DBUILDING_IMAGEPROC)
add_executable(imageproc_tests ${sources})
# The Wolf and Sauvola reference loops in this test must round as Binarize.cpp does (no FMA contraction).
if (NOT MSVC)
  set_source_files_properties(TestBinarize.cpp PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
endif()
target_link_libraries(
    imageproc_tests
    PRIVATE imageproc math foundation ${Qt_Widgets_lib} ${Qt_Xml_lib}
    Boost::unit_test_framework ${EXTRA_LIBS})

add_test(NAME imageproc_tests COMMAND imageproc_tests --log_level=message)
