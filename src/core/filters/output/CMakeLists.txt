set(CMAKE_AUTOUIC ON)

set(ui_files
    ApplyColorsDialog.ui
    OptionsWidget.ui
    OptionsWidgetBinarizationOtsu.ui
    OptionsWidgetBinarizationSauvola.ui
    OptionsWidgetBinarizationWolf.ui
    editing/PictureZonePropDialog.ui)

set(sources
    render/FillEditingCache.cpp render/FillEditingCache.h
    restoration/PaperTexture.cpp restoration/PaperTexture.h PaperTextureOptions.h PaperTextureWidget.cpp PaperTextureWidget.h
    LevelPresetOptions.cpp LevelPresetOptions.h LevelPresetsWidget.cpp LevelPresetsWidget.h
    ApplyColorsDialog.cpp ApplyColorsDialog.h
    render/GrayscaleTonePreview.cpp render/GrayscaleTonePreview.h
    editing/ImageView.cpp editing/ImageView.h
    ImageViewTab.h
    editing/TabbedImageView.cpp editing/TabbedImageView.h
    Filter.cpp Filter.h
    OptionsWidget.cpp OptionsWidget.h
    Task.cpp Task.h
    ProcessPlan.cpp ProcessPlan.h
    OutputFileWrites.cpp OutputFileWrites.h
    CacheDrivenTask.cpp CacheDrivenTask.h
    BatchMemoryEstimate.cpp BatchMemoryEstimate.h
    OutputFreshness.cpp OutputFreshness.h
    render/OutputGenerator.cpp render/OutputGenerator.h
    editing/OutputMargins.h
    Settings.cpp Settings.h
    Thumbnail.cpp Thumbnail.h
    Utils.cpp Utils.h
    Params.cpp Params.h
    BlackWhiteOptions.cpp BlackWhiteOptions.h
    ColorCommonOptions.cpp ColorCommonOptions.h
    RenderParams.cpp RenderParams.h
    ColorParams.cpp ColorParams.h
    OutputImageParams.cpp OutputImageParams.h
    OutputFileParams.cpp OutputFileParams.h
    OutputParams.cpp OutputParams.h
    OutputCleanup.cpp OutputCleanup.h
    PictureLayerProperty.cpp PictureLayerProperty.h
    ZoneCategoryProperty.cpp ZoneCategoryProperty.h
    PictureZonePropFactory.cpp PictureZonePropFactory.h
    editing/PictureZonePropDialog.cpp editing/PictureZonePropDialog.h
    PictureZoneComparator.cpp PictureZoneComparator.h
    editing/PictureZoneEditor.cpp editing/PictureZoneEditor.h
    FillColorProperty.cpp FillColorProperty.h
    FillZonePropFactory.cpp FillZonePropFactory.h
    FillZoneComparator.cpp FillZoneComparator.h
    editing/IsolatedSpot.cpp editing/IsolatedSpot.h
    editing/FillZoneEditor.cpp editing/FillZoneEditor.h
    restoration/FillZoneMerge.cpp restoration/FillZoneMerge.h
    editing/OutputTabBar.cpp editing/OutputTabBar.h
    restoration/TextureFill.cpp restoration/TextureFill.h restoration/TextureSampling.cpp editing/TextureSourceInteraction.cpp editing/TextureSourceInteraction.h
    restoration/TextureFillError.h TextureFailurePlan.cpp TextureFailurePlan.h
    restoration/BinaryDilation.cpp restoration/BinaryDilation.h restoration/QuiltKernels.cpp restoration/QuiltKernels.h
    editing/ColorPickupInteraction.cpp editing/ColorPickupInteraction.h
    render/DespeckleState.cpp render/DespeckleState.h
    editing/DespeckleView.cpp editing/DespeckleView.h
    render/DespeckleVisualization.cpp render/DespeckleVisualization.h
    editing/DewarpingView.cpp editing/DewarpingView.h
    DewarpingOptions.cpp DewarpingOptions.h
    DepthPerception.cpp DepthPerception.h
    SplittingOptions.cpp SplittingOptions.h
    OptionsWidgetBinarizationOtsu.cpp OptionsWidgetBinarizationOtsu.h
    OptionsWidgetBinarizationSauvola.cpp OptionsWidgetBinarizationSauvola.h 
    OptionsWidgetBinarizationWolf.cpp OptionsWidgetBinarizationWolf.h 
    OptionsWidgetBinarization.h 
    PictureShapeOptions.cpp PictureShapeOptions.h 
    OutputProcessingParams.cpp OutputProcessingParams.h
    render/OutputImage.h
    render/OutputImageWithForeground.h
    render/OutputImageWithOriginalBackground.h
    render/OutputImagePlain.cpp render/OutputImagePlain.h
    render/OutputImageWithForegroundMask.cpp render/OutputImageWithForegroundMask.h
    render/OutputImageWithOriginalBackgroundMask.cpp render/OutputImageWithOriginalBackgroundMask.h
    render/OutputImageBuilder.cpp render/OutputImageBuilder.h render/ForegroundType.h)

add_library(output STATIC ${sources} ${ui_files})
find_package(OpenCV CONFIG REQUIRED COMPONENTS core imgproc)
target_sources(output PRIVATE restoration/Restoration.cpp restoration/Restoration.h PaperRestorationOptions.h
    restoration/MatBufferCache.cpp restoration/MatBufferCache.h)
target_include_directories(output PRIVATE ${OpenCV_INCLUDE_DIRS})
target_link_libraries(output PRIVATE opencv_core opencv_imgproc)
target_link_libraries(output PUBLIC core PRIVATE dewarping)
target_include_directories(output PRIVATE "$<TARGET_PROPERTY:TIFF::TIFF,INTERFACE_INCLUDE_DIRECTORIES>")

translation_sources(scantailor ${sources} ${ui_files})

if(BUILD_TESTS)
  add_executable(restoration_integration_checks restoration/RestorationIntegrationChecks.cpp)
  target_include_directories(restoration_integration_checks PRIVATE ${OpenCV_INCLUDE_DIRS} "${CMAKE_CURRENT_BINARY_DIR}/output_autogen/include")
  target_link_libraries(restoration_integration_checks PRIVATE output dewarping TIFF::TIFF)
  add_test(NAME restoration_integration_checks COMMAND restoration_integration_checks)
  set_tests_properties(restoration_integration_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

if(BUILD_TESTS)
  add_executable(paper_texture_checks PaperTextureChecks.cpp)
  target_link_libraries(paper_texture_checks PRIVATE output dewarping TIFF::TIFF)
  target_include_directories(paper_texture_checks PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/output_autogen/include" "$<TARGET_PROPERTY:TIFF::TIFF,INTERFACE_INCLUDE_DIRECTORIES>")
  add_test(NAME paper_texture_checks COMMAND paper_texture_checks)
  set_tests_properties(paper_texture_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()


if(BUILD_TESTS)
  add_executable(texture_fill_checks restoration/TextureFillChecks.cpp ${SCANTAILOR_RESOURCES_DIR}/resources.qrc ${SCANTAILOR_RESOURCES_DIR}/dark_scheme/dark_scheme.qrc)
  set_target_properties(texture_fill_checks PROPERTIES AUTORCC ON)
  target_link_libraries(texture_fill_checks PRIVATE output dewarping TIFF::TIFF)
  target_include_directories(texture_fill_checks PRIVATE ${OpenCV_INCLUDE_DIRS} "$<TARGET_PROPERTY:TIFF::TIFF,INTERFACE_INCLUDE_DIRECTORIES>")
  add_test(NAME texture_fill_checks COMMAND texture_fill_checks)
  set_tests_properties(texture_fill_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# Native output UI checks use the same generated form as the output library.
if(TARGET texture_fill_checks)
  target_include_directories(texture_fill_checks PRIVATE ${OpenCV_INCLUDE_DIRS} "${CMAKE_CURRENT_BINARY_DIR}/output_autogen/include")
endif()

if(BUILD_TESTS)
  add_executable(edge_cleanup_checks restoration/EdgeCleanupChecks.cpp restoration/EdgeCleanupReference.cpp)
  target_include_directories(edge_cleanup_checks PRIVATE ${OpenCV_INCLUDE_DIRS})
  target_link_libraries(edge_cleanup_checks PRIVATE output dewarping TIFF::TIFF opencv_core opencv_imgproc)
  add_test(NAME edge_cleanup_checks COMMAND edge_cleanup_checks)
  set_tests_properties(edge_cleanup_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
endif()

if(BUILD_TESTS)
  add_executable(output_freshness_checks OutputFreshnessChecks.cpp)
  target_include_directories(output_freshness_checks PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/output_autogen/include")
  target_link_libraries(output_freshness_checks PRIVATE output dewarping TIFF::TIFF)
  add_test(NAME output_freshness_checks COMMAND output_freshness_checks)
  set_tests_properties(output_freshness_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

if(BUILD_TESTS)
  add_executable(output_task_checks OutputTaskChecks.cpp)
  target_include_directories(output_task_checks PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/output_autogen/include")
  target_link_libraries(output_task_checks PRIVATE output dewarping TIFF::TIFF)
  add_test(NAME output_task_checks COMMAND output_task_checks)
  set_tests_properties(output_task_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

if(BUILD_TESTS)
  add_executable(fill_zone_merge_checks FillZoneMergeChecks.cpp)
  target_include_directories(fill_zone_merge_checks PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/output_autogen/include")
  target_link_libraries(fill_zone_merge_checks PRIVATE output dewarping TIFF::TIFF)
  add_test(NAME fill_zone_merge_checks COMMAND fill_zone_merge_checks)
  set_tests_properties(fill_zone_merge_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

if(BUILD_TESTS)
 add_executable(output_ui_checks OutputUiChecks.cpp ${SCANTAILOR_RESOURCES_DIR}/resources.qrc ${SCANTAILOR_RESOURCES_DIR}/dark_scheme/dark_scheme.qrc)
 set_target_properties(output_ui_checks PROPERTIES AUTORCC ON)
 target_include_directories(output_ui_checks PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/output_autogen/include")
 target_link_libraries(output_ui_checks PRIVATE output dewarping TIFF::TIFF)
 add_test(NAME output_ui_checks COMMAND output_ui_checks)
 set_tests_properties(output_ui_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

if(BUILD_TESTS)
  add_executable(banded_blur_checks restoration/BandedBlurChecks.cpp)
  target_include_directories(banded_blur_checks PRIVATE ${OpenCV_INCLUDE_DIRS})
  target_link_libraries(banded_blur_checks PRIVATE output dewarping TIFF::TIFF opencv_core opencv_imgproc)
  add_test(NAME banded_blur_checks COMMAND banded_blur_checks)
  set_tests_properties(banded_blur_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
endif()

if(BUILD_TESTS)
  add_executable(binary_dilation_checks restoration/BinaryDilationChecks.cpp)
  target_include_directories(binary_dilation_checks PRIVATE ${OpenCV_INCLUDE_DIRS})
  target_link_libraries(binary_dilation_checks PRIVATE output dewarping TIFF::TIFF opencv_core opencv_imgproc)
  add_test(NAME binary_dilation_checks COMMAND binary_dilation_checks)
  set_tests_properties(binary_dilation_checks PROPERTIES TIMEOUT 120)
endif()

if(BUILD_TESTS)
  add_executable(mat_buffer_cache_checks restoration/MatBufferCacheChecks.cpp)
  target_include_directories(mat_buffer_cache_checks PRIVATE ${OpenCV_INCLUDE_DIRS})
  target_link_libraries(mat_buffer_cache_checks PRIVATE output dewarping TIFF::TIFF opencv_core)
  add_test(NAME mat_buffer_cache_checks COMMAND mat_buffer_cache_checks)
  set_tests_properties(mat_buffer_cache_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120
                                                     SKIP_RETURN_CODE 77)
endif()
