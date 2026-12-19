set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

set(target_name scantailor-advanced)

set(resource_files
    resources.qrc
    dark_scheme/dark_scheme.qrc
    light_scheme/light_scheme.qrc)
list_items_prepend(resource_files "${SCANTAILOR_RESOURCES_DIR}/")

set(gui_only_sources
    RelinkablePathVisualization.cpp RelinkablePathVisualization.h
    RelinkingModel.cpp RelinkingModel.h
    RelinkingSortingModel.cpp RelinkingSortingModel.h
    RelinkingListView.cpp RelinkingListView.h
    RelinkingDialog.cpp RelinkingDialog.h
    FileChooserIcons.cpp FileChooserIcons.h
    SidePanelWidths.cpp SidePanelWidths.h
    SettingsDialog.cpp SettingsDialog.h
    FixDpiDialog.cpp FixDpiDialog.h
    LoadFilesStatusDialog.cpp LoadFilesStatusDialog.h
    ProjectCreationContext.cpp ProjectCreationContext.h
    ProjectOpeningContext.cpp ProjectOpeningContext.h
    PartialProjectPrompt.cpp PartialProjectPrompt.h
    OutOfMemoryDialog.cpp OutOfMemoryDialog.h
    ThumbnailSequence.cpp ThumbnailSequence.h
    ThumbnailDragDrop.cpp ThumbnailDragDrop.h
    FacingPagesLayout.cpp FacingPagesLayout.h
    ThumbnailLayoutControl.cpp ThumbnailLayoutControl.h
    ProjectFilesDialog.cpp ProjectFilesDialog.h
    NewOpenProjectPanel.cpp NewOpenProjectPanel.h
    ProjectInfoDialog.cpp ProjectInfoDialog.h
    SegmentBar.cpp SegmentBar.h
    ComicBookDialog.cpp ComicBookDialog.h
    ComicBookExporter.cpp ComicBookExporter.h
    PagePreviewWindow.cpp PagePreviewWindow.h
    ComicBookExport.cpp ComicBookExport.h
    ShowInExplorer.cpp ShowInExplorer.h
    PdfImportDialog.cpp PdfImportDialog.h
    SystemLoadWidget.cpp SystemLoadWidget.h
    MainWindow.cpp MainWindow.h SourceImageOpener.cpp SourceImageOpener.h
    main.cpp
    StatusBarPanel.cpp StatusBarPanel.h
    BatchEndAlarm.cpp BatchEndAlarm.h
    DefaultParamsDialog.cpp DefaultParamsDialog.h)

set(gui_only_ui_files
    AboutDialog.ui
    BatchProcessingLowerPanel.ui
    DefaultParamsDialog.ui
    FixDpiDialog.ui
    LoadFilesStatusDialog.ui
    MainWindow.ui
    OutOfMemoryDialog.ui
    ProjectFilesDialog.ui
    RelinkingDialog.ui
    RemovePagesDialog.ui
    SettingsDialog.ui
    StatusBarPanel.ui
    SystemLoadWidget.ui)

# Everything of the window except main(): compiled once and linked into scantailor, home_screen_checks and
# page_job_checks.
set(home_check_sources ${gui_only_sources})
list(REMOVE_ITEM home_check_sources main.cpp)

add_library(sta_gui OBJECT ${home_check_sources} ${gui_only_ui_files})
target_link_libraries(sta_gui PUBLIC core ${EXTRA_LIBS})
target_include_directories(
    sta_gui
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/src/dewarping" "${CMAKE_SOURCE_DIR}/src/core/zones"
    "$<TARGET_PROPERTY:TIFF::TIFF,INTERFACE_INCLUDE_DIRECTORIES>"
    "${CMAKE_CURRENT_BINARY_DIR}/sta_gui_autogen/include")
if(MSVC)
  # The checks print stacks with line numbers; the production link has no /DEBUG, so the program is unchanged.
  target_compile_options(sta_gui PRIVATE /Zi)
endif()

set(win32_resource_file "")
if (WIN32)
  string(REPLACE "/" "\\\\" SCANTAILOR_WIN_DIR_NATIVE "${SCANTAILOR_RESOURCES_DIR}/win32")
  configure_file("${SCANTAILOR_RESOURCES_DIR}/win32/resources.rc.in" "${CMAKE_BINARY_DIR}/resources.rc" @ONLY)
  set(rc_file "${CMAKE_BINARY_DIR}/resources.rc")
  file(GLOB win32_resources "${SCANTAILOR_RESOURCES_DIR}/win32/*.ico")
  set_source_files_properties(
      "${rc_file}" PROPERTIES
      OBJECT_DEPENDS ${win32_resources})
  if (MINGW)
    # CMake doesn't know how to process .rc files with MinGW.
    set(win32_resource_file "${CMAKE_BINARY_DIR}/win32_resources.o")
    add_custom_command(
        OUTPUT "${win32_resource_file}"
        WORKING_DIRECTORY "${SCANTAILOR_RESOURCES_DIR}/win32"
        COMMAND windres -i "${rc_file}" -o "${win32_resource_file}"
        MAIN_DEPENDENCY "${rc_file}"
        DEPENDS ${win32_resources})
  else()
    set(win32_resource_file "${rc_file}")
  endif()
endif()

add_executable(
    ${target_name} WIN32 main.cpp
    ${resource_files} ${win32_resource_file})
target_link_libraries(
    ${target_name}
    PRIVATE sta_gui core ${EXTRA_LIBS})
target_include_directories(
    ${target_name}
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/src/dewarping" "${CMAKE_SOURCE_DIR}/src/core/zones"
    "$<TARGET_PROPERTY:TIFF::TIFF,INTERFACE_INCLUDE_DIRECTORIES>")
if (APPLE)
  # A Mac application is a bundle: scantailor-advanced.app with the program, the icon and (copied by the top
  # CMakeLists.txt) the translations. Qt's libraries are added afterwards with macdeployqt (see README).
  set(STA_BUNDLE_EXECUTABLE "${target_name}")
  set(STA_BUNDLE_VERSION "${VERSION}")
  configure_file("${SCANTAILOR_RESOURCES_DIR}/macos/Info.plist.in" "${CMAKE_BINARY_DIR}/Info.plist" @ONLY)
  set(mac_icon "${SCANTAILOR_RESOURCES_DIR}/macos/scantailor.icns")
  set_source_files_properties("${mac_icon}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  target_sources(${target_name} PRIVATE "${mac_icon}")
  set_target_properties(
      ${target_name} PROPERTIES
      MACOSX_BUNDLE TRUE
      MACOSX_BUNDLE_INFO_PLIST "${CMAKE_BINARY_DIR}/Info.plist")
  install(TARGETS ${target_name} BUNDLE DESTINATION ".")
else()
  install(TARGETS ${target_name} RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()

if(BUILD_TESTS)
  add_executable(default_params_restoration_checks DefaultParamsRestorationChecks.cpp DefaultParamsDialog.cpp DefaultParamsDialog.h DefaultParamsDialog.ui ${resource_files})
  target_include_directories(default_params_restoration_checks PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(default_params_restoration_checks PRIVATE core)
  add_test(NAME default_params_restoration_checks COMMAND default_params_restoration_checks)
  set_tests_properties(default_params_restoration_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

  add_executable(default_params_coverage_checks DefaultParamsCoverageChecks.cpp DefaultParamsDialog.cpp DefaultParamsDialog.h DefaultParamsDialog.ui ${resource_files})
  target_include_directories(default_params_coverage_checks PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(default_params_coverage_checks PRIVATE core)
  add_test(NAME default_params_coverage_checks COMMAND default_params_coverage_checks)
  set_tests_properties(default_params_coverage_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

if (WIN32)
  #manage plugins with windeployqt.
  add_custom_command(
    TARGET ${target_name}
    POST_BUILD
    COMMAND ${QT_BINDIR}/windeployqt  $<TARGET_FILE:${target_name}>
    COMMENT "deploy qt files alongside binary (e.g. plugins)"
  )
  install(CODE "execute_process(COMMAND \"${QT_BINDIR}/windeployqt\" \"\$\{CMAKE_INSTALL_PREFIX\}\")")
endif()

translation_sources(${target_name} ${gui_only_sources} ${gui_only_ui_files})

if(WIN32)
  set_target_properties(${target_name} PROPERTIES OUTPUT_NAME scantailor)
endif()

if(BUILD_TESTS)
  # The thumbnail list's "Facing pages" arithmetic, without any widget.
  add_executable(facing_pages_layout_tests tests/main.cpp tests/TestFacingPagesLayout.cpp FacingPagesLayout.cpp
                 FacingPagesLayout.h)
  target_include_directories(facing_pages_layout_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(facing_pages_layout_tests PRIVATE Qt6::Core Boost::unit_test_framework)
  add_test(NAME facing_pages_layout_tests COMMAND facing_pages_layout_tests --log_level=message)
endif()

if(BUILD_TESTS)
  add_executable(deskew_upgrade_checks DeskewUpgradeChecks.cpp ${resource_files})
  target_include_directories(deskew_upgrade_checks PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/src/core/filters/deskew/deskew_autogen/include")
  target_link_libraries(deskew_upgrade_checks PRIVATE core)
  add_test(NAME deskew_upgrade_checks COMMAND deskew_upgrade_checks)
  set_tests_properties(deskew_upgrade_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

if(BUILD_TESTS)
  add_executable(project_output_probe ProjectOutputProbe.cpp ${resource_files})
  find_package(OpenCV CONFIG REQUIRED COMPONENTS core)
  target_include_directories(project_output_probe PRIVATE ${OpenCV_INCLUDE_DIRS})
  target_link_libraries(project_output_probe PRIVATE core opencv_core)
  add_test(NAME worker_exception_checks COMMAND project_output_probe --worker-error-check)
  set_tests_properties(worker_exception_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  add_executable(project_info_text_checks ProjectInfoTextChecks.cpp ProjectInfoDialog.cpp ProjectInfoDialog.h SegmentBar.cpp SegmentBar.h ShowInExplorer.cpp ShowInExplorer.h ${resource_files})
  target_include_directories(project_info_text_checks PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(project_info_text_checks PRIVATE core)
  add_test(NAME project_info_text_checks COMMAND project_info_text_checks)
  set_tests_properties(project_info_text_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  add_executable(safe_write_checks SafeWriteChecks.cpp ComicBookExport.cpp ${resource_files})
  target_include_directories(safe_write_checks PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(safe_write_checks PRIVATE core)
  add_test(NAME safe_write_checks COMMAND safe_write_checks)
  set_tests_properties(safe_write_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  add_executable(source_image_opener_checks SourceImageOpenerChecks.cpp SourceImageOpener.cpp ${resource_files})
  target_include_directories(source_image_opener_checks PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(source_image_opener_checks PRIVATE core)
  add_test(NAME source_image_opener_checks COMMAND source_image_opener_checks)
  set_tests_properties(source_image_opener_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  add_executable(jpeg_reader_checks JpegReaderChecks.cpp)
  target_link_libraries(jpeg_reader_checks PRIVATE core)
  add_test(NAME jpeg_reader_checks COMMAND jpeg_reader_checks)
  set_tests_properties(jpeg_reader_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  # Both color schemes render from the shared template and their value files.
  add_executable(style_sheet_template_checks StyleSheetTemplateChecks.cpp ${resource_files})
  target_link_libraries(style_sheet_template_checks PRIVATE core)
  add_test(NAME style_sheet_template_checks COMMAND style_sheet_template_checks)
  # The recolored SVG icons are drawn once and reused, and follow the palette.
  add_executable(styled_icon_checks StyledIconChecks.cpp ${resource_files})
  target_link_libraries(styled_icon_checks PRIVATE core)
  add_test(NAME styled_icon_checks COMMAND styled_icon_checks)
  set_tests_properties(styled_icon_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

if(BUILD_TESTS)
  # Atomic project and output writes, output write errors, newer-project warning (1.0.99).
  add_executable(reliability_checks ReliabilityChecks.cpp ProjectOpeningContext.cpp ProjectOpeningContext.h
                 PartialProjectPrompt.cpp PartialProjectPrompt.h
                 FixDpiDialog.cpp FixDpiDialog.h FixDpiDialog.ui ${resource_files})
  target_include_directories(reliability_checks PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                             "${CMAKE_SOURCE_DIR}/src/dewarping" "${CMAKE_SOURCE_DIR}/src/core/zones"
                             "$<TARGET_PROPERTY:TIFF::TIFF,INTERFACE_INCLUDE_DIRECTORIES>")
  target_link_libraries(reliability_checks PRIVATE core)
  foreach(check project_save tiff_write output_write_error project_revision skipped_records app_log output_cleanup settings_keys)
    string(REPLACE "_" "-" mode "${check}")
    add_test(NAME ${check}_checks COMMAND reliability_checks --${mode})
    set_tests_properties(${check}_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 180)
  endforeach()
endif()

if(BUILD_TESTS)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  add_executable(home_screen_checks HomeScreenChecks.cpp
                 checks/ScenarioHarness.cpp checks/ScenarioHarness.h checks/ScenarioModes.h
                 checks/SyntheticProject.cpp checks/SyntheticProject.h checks/SyntheticRecipes.cpp
                 checks/SyntheticSettings.cpp checks/SyntheticSettings.h
                 checks/ProjectScenarios.cpp checks/ImportAndDialogScenarios.cpp
                 checks/NavigationScenarios.cpp checks/FacingPagesScenarios.cpp checks/StageScenarios.cpp checks/DetectionProbes.cpp
                 checks/OutputScenarios.cpp checks/PreviewScenarios.cpp checks/ComicScenarios.cpp
                 checks/LookScenarios.cpp checks/TextScenarios.cpp ${resource_files})
  target_link_libraries(home_screen_checks PRIVATE sta_gui core Qt6::Test ${EXTRA_LIBS})
  if(MSVC)
    target_link_libraries(home_screen_checks PRIVATE dbghelp)
    target_compile_options(home_screen_checks PRIVATE /Zi)
    target_link_options(home_screen_checks PRIVATE /DEBUG)
  endif()
  target_include_directories(home_screen_checks PRIVATE "${CMAKE_SOURCE_DIR}/src/dewarping" "${CMAKE_SOURCE_DIR}/src/core/zones" "${CMAKE_CURRENT_SOURCE_DIR}" "$<TARGET_PROPERTY:TIFF::TIFF,INTERFACE_INCLUDE_DIRECTORIES>")
  add_test(NAME home_screen_checks COMMAND home_screen_checks)
  set_tests_properties(home_screen_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  # A cancelled page task that already wrote its output must still refresh its thumbnail (1.0.100).
  add_test(NAME dropped_task_thumbnail_checks COMMAND home_screen_checks --dropped-task)
  set_tests_properties(dropped_task_thumbnail_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
  # A failed page (a missing paper background) stops the batch and keeps its error on screen; a project
  # switch clears the Preview render queue (audit F3, F6).
  add_test(NAME failed_page_batch_checks COMMAND home_screen_checks --failed-page)
  set_tests_properties(failed_page_batch_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
  add_test(NAME preview_queue_checks COMMAND home_screen_checks --preview-queue)
  set_tests_properties(preview_queue_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)

  # A scenario mode of home_screen_checks on a project generated for it at test time (checks/SyntheticProject.cpp,
  # checks/SyntheticRecipes.cpp, checks/SyntheticSettings.cpp): each run writes its own pages and project into a
  # temporary folder, so the entries are safe under ctest -j. Stored settings are written through STA's own classes.
  # The flag and its arguments are those of tools/Release-Check.ps1, which runs the same modes on a real book.
  # Exit code 77 means the check cannot run on this machine (the comic book check without WinRAR): CTest skips it.
  # Options: ARGS (arguments after the flag), LABELS (besides "scenario"), ENV (environment besides offscreen).
  function(sta_scenario_check name flag timeout)
    cmake_parse_arguments(SCENARIO "" "" "ARGS;LABELS;ENV" ${ARGN})
    add_test(NAME scenario_${name} COMMAND home_screen_checks --synthetic ${flag} ${SCENARIO_ARGS})
    set(scenario_environment "QT_QPA_PLATFORM=offscreen" ${SCENARIO_ENV})
    set_tests_properties(scenario_${name} PROPERTIES
      ENVIRONMENT "${scenario_environment}"
      TIMEOUT ${timeout}
      LABELS "scenario;${SCENARIO_LABELS}"
      SKIP_RETURN_CODE 77)
  endfunction()

  sta_scenario_check(sorted_endpoints --sorted-endpoints 120)
  sta_scenario_check(auto_content --auto-content-project 120)
  sta_scenario_check(shutdown --shutdown-project 120)
  sta_scenario_check(wheel --wheel-project 120)
  sta_scenario_check(window --window-project 120)
  sta_scenario_check(theme --theme-project 120)
  sta_scenario_check(thumb_dnd --thumb-dnd-project 120)
  sta_scenario_check(facing_pages --facing-pages-project 180)
  sta_scenario_check(dialogs_ux --dialogs-ux 120)
  sta_scenario_check(tab_order --tab-order-project 120)
  sta_scenario_check(insert_order --insert-order-project 120)
  sta_scenario_check(level_presets --level-presets-project 120)
  sta_scenario_check(pdf_import --pdf-import 120)
  sta_scenario_check(hotkeys --hotkeys-project 120)
  sta_scenario_check(select_all --select-all-project 120)
  sta_scenario_check(end_key --end-key-project 120)
  sta_scenario_check(preview_fill --preview-fill-project 120)
  sta_scenario_check(panel_style --panel-style-project 120)
  sta_scenario_check(ui_consistency --ui-consistency-project 120)
  sta_scenario_check(shift_step --shift-step-project 120)
  sta_scenario_check(deskew_frame_project --deskew-frame-project 120)
  sta_scenario_check(deskew_frame --deskew-frame 120)
  sta_scenario_check(content_box_holes --content-box-holes 120)
  # The release check runs this one at 125 percent in the light scheme: the dividers must be one screen pixel.
  sta_scenario_check(file_menu --file-menu-shot 120 ENV "QT_SCALE_FACTOR=1.25;STA_SCHEME=light")
  sta_scenario_check(panel_steady --panel-steady-project 120)
  sta_scenario_check(deskew_instant --deskew-instant-project 120)
  sta_scenario_check(content_trim --content-trim-project 180)
  sta_scenario_check(fill_background --fill-background-project 120)
  sta_scenario_check(fill_export --fill-export-project 180)
  sta_scenario_check(spot_near_zone --spot-near-zone-project 120)
  sta_scenario_check(geometry --geometry-project 120)
  sta_scenario_check(oblique_kept --oblique-kept-project 120)
  sta_scenario_check(project_info --project-info-project 180)
  sta_scenario_check(relink_extras --relink-extras-project 180)
  sta_scenario_check(file_chooser_icons --file-chooser-icons-project 120)
  sta_scenario_check(relink_output_folder --relink-output-folder 120)
  # A 1280-pixel laptop screen (a 1920-pixel one at 150% scaling). Qt reads the file relative to the test's folder:
  # a path with a drive letter would end the platform name at its colon.
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/laptop-screen.json"
       "{\"screens\": [{\"name\": \"laptop\", \"x\": 0, \"y\": 0, \"width\": 1280, \"height\": 720, "
       "\"logicalDpi\": 96, \"logicalBaseDpi\": 96, \"dpr\": 1}]}\n")
  sta_scenario_check(laptop_panels --laptop-panels-project 120
                     ENV "QT_QPA_PLATFORM=offscreen:configfile=laptop-screen.json")
  # The slowest ones: seconds each on a quiet machine, a few times that under ctest -j.
  sta_scenario_check(languages --languages-project 300 LABELS slow)
  sta_scenario_check(preview --preview-project 300 LABELS slow)
  sta_scenario_check(comic --comic-project 300 LABELS slow)
  # Not registered, with the reason:
  #  --manual-scenes      screenshots for the manual; needs a JSON file from outside and asserts nothing.
  #  --spot-at-project, --content-box-probe, --oblique-probe
  #                       diagnostics without assertions; they fail only on unreadable input.
  #  --perf-timings, --navigation-project
  #                       measurements: they never fail on speed, and times on 400x600 pages mean nothing. They stay
  #                       in the release check on the real book.
  #  --qt-translations    needs Qt's own qt_xx.qm files (a packaged build), which a build tree does not hold.

  # Page job scheduler, batch-end sound command, project session and comic book processing (Phase 3).
  # Built from the window's sources, because the comic book exporter creates the dialog.
  add_executable(page_job_checks PageJobChecks.cpp ${resource_files})
  target_link_libraries(page_job_checks PRIVATE sta_gui core ${EXTRA_LIBS})
  target_include_directories(page_job_checks PRIVATE "${CMAKE_SOURCE_DIR}/src/dewarping" "${CMAKE_SOURCE_DIR}/src/core/zones" "${CMAKE_CURRENT_SOURCE_DIR}" "$<TARGET_PROPERTY:TIFF::TIFF,INTERFACE_INCLUDE_DIRECTORIES>")
  foreach(check page_job_scheduler batch_end_alarm project_session)
    string(REPLACE "_" "-" mode "${check}")
    add_test(NAME ${check}_checks COMMAND page_job_checks --${mode})
    set_tests_properties(${check}_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 180)
  endforeach()
  add_test(NAME comic_processing_checks COMMAND page_job_checks --comic-processing)
  set_tests_properties(comic_processing_checks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
endif()
