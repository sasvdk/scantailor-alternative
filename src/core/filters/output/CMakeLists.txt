set(CMAKE_AUTOUIC ON)

set(ui_files
    ApplyColorsDialog.ui
    ChangeDewarpingDialog.ui
    ChangeDpiDialog.ui
    OptionsWidget.ui
    OptionsWidgetBinarizationOtsu.ui
    OptionsWidgetBinarizationSauvola.ui
    OptionsWidgetBinarizationWolf.ui
    PictureZonePropDialog.ui)

set(sources
    FillEditingCache.cpp FillEditingCache.h
    PaperTexture.cpp PaperTexture.h PaperTextureOptions.h PaperTextureWidget.cpp PaperTextureWidget.h
    LevelPresetOptions.cpp LevelPresetOptions.h LevelPresetsWidget.cpp LevelPresetsWidget.h
    ApplyColorsDialog.cpp ApplyColorsDialog.h
    ChangeDpiDialog.cpp ChangeDpiDialog.h
    GrayscaleTonePreview.cpp GrayscaleTonePreview.h
    ImageView.cpp ImageView.h
    ImageViewTab.h
    TabbedImageView.cpp TabbedImageView.h
    Filter.cpp Filter.h
    OptionsWidget.cpp OptionsWidget.h
    Task.cpp Task.h
    CacheDrivenTask.cpp CacheDrivenTask.h
    OutputGenerator.cpp OutputGenerator.h
    OutputMargins.h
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
    PictureLayerProperty.cpp PictureLayerProperty.h
    ZoneCategoryProperty.cpp ZoneCategoryProperty.h
    PictureZonePropFactory.cpp PictureZonePropFactory.h
    PictureZonePropDialog.cpp PictureZonePropDialog.h
    PictureZoneComparator.cpp PictureZoneComparator.h
    PictureZoneEditor.cpp PictureZoneEditor.h
    FillColorProperty.cpp FillColorProperty.h
    FillZonePropFactory.cpp FillZonePropFactory.h
    FillZoneComparator.cpp FillZoneComparator.h
    IsolatedSpot.cpp IsolatedSpot.h
    FillZoneEditor.cpp FillZoneEditor.h
    OutputTabBar.cpp OutputTabBar.h
    TextureFill.cpp TextureFill.h TextureSampling.cpp TextureSourceInteraction.cpp TextureSourceInteraction.h
    ColorPickupInteraction.cpp ColorPickupInteraction.h
    DespeckleState.cpp DespeckleState.h
    DespeckleView.cpp DespeckleView.h
    DespeckleVisualization.cpp DespeckleVisualization.h
    DespeckleLevel.cpp DespeckleLevel.h
    DewarpingView.cpp DewarpingView.h
    DewarpingOptions.cpp DewarpingOptions.h
    ChangeDewarpingDialog.cpp ChangeDewarpingDialog.h
    DepthPerception.cpp DepthPerception.h
    SplittingOptions.cpp SplittingOptions.h
    OptionsWidgetBinarizationOtsu.cpp OptionsWidgetBinarizationOtsu.h
    OptionsWidgetBinarizationSauvola.cpp OptionsWidgetBinarizationSauvola.h 
    OptionsWidgetBinarizationWolf.cpp OptionsWidgetBinarizationWolf.h 
    OptionsWidgetBinarization.h 
    PictureShapeOptions.cpp PictureShapeOptions.h 
    OutputProcessingParams.cpp OutputProcessingParams.h
    OutputImage.h
    OutputImageWithForeground.h
    OutputImageWithOriginalBackground.h
    OutputImagePlain.cpp OutputImagePlain.h
    OutputImageWithForegroundMask.cpp OutputImageWithForegroundMask.h
    OutputImageWithOriginalBackgroundMask.cpp OutputImageWithOriginalBackgroundMask.h
    OutputImageBuilder.cpp OutputImageBuilder.h ForegroundType.h)

add_library(output STATIC ${sources} ${ui_files})
find_package(OpenCV CONFIG REQUIRED COMPONENTS core imgproc)
target_sources(output PRIVATE restoration/Restoration.cpp restoration/Restoration.h PaperRestorationOptions.h)
target_include_directories(output PRIVATE ${OpenCV_INCLUDE_DIRS})
target_link_libraries(output PRIVATE opencv_core opencv_imgproc)
target_link_libraries(output PUBLIC core PRIVATE dewarping)
target_include_directories(output PRIVATE "$<TARGET_PROPERTY:TIFF::TIFF,INTERFACE_INCLUDE_DIRECTORIES>")

translation_sources(scantailor ${sources} ${ui_files})

if(BUILD_TESTS)
  add_executable(restoration_integration_checks RestorationIntegrationChecks.cpp)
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
  add_executable(texture_fill_checks TextureFillChecks.cpp ${SCANTAILOR_RESOURCES_DIR}/resources.qrc ${SCANTAILOR_RESOURCES_DIR}/dark_scheme/dark_scheme.qrc)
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
  add_executable(edge_cleanup_checks EdgeCleanupChecks.cpp EdgeCleanupReference.cpp)
  target_include_directories(edge_cleanup_checks PRIVATE ${OpenCV_INCLUDE_DIRS})
  target_link_libraries(edge_cleanup_checks PRIVATE output dewarping TIFF::TIFF opencv_core opencv_imgproc)
  add_test(NAME edge_cleanup_checks COMMAND edge_cleanup_checks)
  set_tests_properties(edge_cleanup_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
endif()

if(BUILD_TESTS)
 add_executable(output_ui_checks OutputUiChecks.cpp ${SCANTAILOR_RESOURCES_DIR}/resources.qrc ${SCANTAILOR_RESOURCES_DIR}/dark_scheme/dark_scheme.qrc)
 set_target_properties(output_ui_checks PROPERTIES AUTORCC ON)
 target_include_directories(output_ui_checks PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/output_autogen/include")
 target_link_libraries(output_ui_checks PRIVATE output dewarping TIFF::TIFF)
 add_test(NAME output_ui_checks COMMAND output_ui_checks)
 set_tests_properties(output_ui_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
