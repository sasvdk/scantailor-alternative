set(CMAKE_AUTOUIC ON)

set(ui_files
    ApplyDialog.ui
    OptionsWidget.ui)

set(sources
    ImageView.cpp ImageView.h
    Filter.cpp Filter.h
    OptionsWidget.cpp OptionsWidget.h
    ApplyDialog.cpp ApplyDialog.h
    ContentBoxFinder.cpp ContentBoxFinder.h
    GarbageMap.cpp GarbageMap.h
    PageFinder.cpp PageFinder.h
    Task.cpp Task.h
    CacheDrivenTask.cpp CacheDrivenTask.h
    Dependencies.cpp Dependencies.h
    Params.cpp Params.h
    Settings.cpp Settings.h
    Thumbnail.cpp Thumbnail.h
    PhysSizeCalc.cpp PhysSizeCalc.h
    OrderByWidthProvider.cpp OrderByWidthProvider.h
    OrderByHeightProvider.cpp OrderByHeightProvider.h
    Utils.cpp Utils.h)

add_library(select_content STATIC ${sources} ${ui_files})
target_link_libraries(select_content PUBLIC core)

translation_sources(scantailor ${sources} ${ui_files})

if(BUILD_TESTS)
  add_executable(garbage_map_checks GarbageMapChecks.cpp)
  target_link_libraries(garbage_map_checks PRIVATE select_content)
  add_test(NAME garbage_map_checks COMMAND garbage_map_checks)
  set_tests_properties(garbage_map_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
endif()
