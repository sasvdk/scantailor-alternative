set(CMAKE_AUTOUIC ON)

set(ui_files
    ApplyDialog.ui
    ApplyMarginsDialog.ui
    OptionsWidget.ui)

set(sources
    Utils.cpp Utils.h
    ImageView.cpp ImageView.h
    Filter.cpp Filter.h
    OptionsWidget.cpp OptionsWidget.h
    Task.cpp Task.h
    CacheDrivenTask.cpp CacheDrivenTask.h
    Params.cpp Params.h
    Settings.cpp Settings.h
    Thumbnail.cpp Thumbnail.h
    ApplyDialog.cpp ApplyDialog.h
    ApplyMarginsDialog.cpp ApplyMarginsDialog.h
    Alignment.cpp Alignment.h
    OrderByWidthProvider.cpp OrderByWidthProvider.h
    OrderByHeightProvider.cpp OrderByHeightProvider.h
    Guide.cpp Guide.h)

add_library(page_layout STATIC ${sources} ${ui_files})
target_link_libraries(page_layout PUBLIC core)

translation_sources(scantailor ${sources} ${ui_files})

if(BUILD_TESTS)
  add_executable(guide_placement_checks GuidePlacementChecks.cpp)
  target_include_directories(guide_placement_checks PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/page_layout_autogen/include")
  target_link_libraries(guide_placement_checks PRIVATE page_layout)
  foreach(scale 1 1.25 1.5)
    add_test(NAME guide_placement_scale_${scale} COMMAND guide_placement_checks)
    set_tests_properties(guide_placement_scale_${scale} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=${scale}")
  endforeach()
endif()
