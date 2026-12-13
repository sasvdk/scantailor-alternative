# Testing ScanTailor Alternative

All tests and check programs are built when `BUILD_TESTS` is on (the default) and run with CTest:

```
cd build
ctest --output-on-failure
```

The programs that open windows run with `QT_QPA_PLATFORM=offscreen`, which CTest sets for them,
so nothing appears on screen. Qt's plugins must be found (`QT_PLUGIN_PATH`), and the Qt and build
folders must be on `PATH`.

## What there is

| Group | Programs | What they cover |
|---|---|---|
| Unit tests (Boost.Test) | `math_tests`, `foundation_tests`, `imageproc_tests`, `core_tests` | Math, geometry and image primitives; page identity and ranges; margins; deskew frame and oblique finding |
| Widget smoke tests (Qt Test) | `qt_tests` | Units, file-name ordering, a few basic widgets |
| Reliability | `reliability_checks` (four CTest entries) | Safe saving of the project and of output images, the error shown when an output file cannot be written, the warning for a project from a newer build, the log file |
| Page jobs, project session, comic book processing | `page_job_checks` (four CTest entries: `page_job_scheduler_checks`, `batch_end_alarm_checks`, `project_session_checks`, `comic_processing_checks`) | Which result goes to which receiver (page on screen, batch, render-ahead, fill export, comic page, Preview render), cancelling, the batch limits and end, shutdown; splitting the batch-end sound command without a shell; the open project (replace, save and reopen, unsaved changes, backup on close, insert, relink, page task and readiness check, erasing output files); Process pages of the comic book exporter (one page at a time, stop, refused during a batch, stopped when the project is replaced) |
| Output stage | `restoration_integration_checks`, `paper_texture_checks`, `texture_fill_checks`, `edge_cleanup_checks`, `output_ui_checks` | Paper restoration, backgrounds, fill zones and texture fills, edge cleanup, the Output panel |
| Margins | `guide_placement_checks` (at three screen scales) | Guides |
| Application | `home_screen_checks`, `dropped_task_thumbnail_checks`, `default_params_restoration_checks`, `deskew_upgrade_checks`, `source_image_opener_checks`, `worker_exception_checks` | The home screen and reopening projects, thumbnails after a cancelled task, default parameters, reading older deskew settings, opening a scan in an editor, errors in a page task |

The check programs are plain executables that print what they checked and return 0 or 1.

## Checks that need a project

`home_screen_checks` has about 40 further modes of the form
`home_screen_checks --<mode> <project.ScanTailor>`. They drive the real main window on a real
project (panels, hotkeys, Preview, comic book export, PDF import, languages and more).
`tools/Release-Check.ps1` runs them on a copy of a real book. Always give them a copy of a project
with its own output folder: they process pages and write output.

CTest runs 35 of them on a project that is generated for each run
(`home_screen_checks --synthetic <mode flag>`, entries `scenario_<name>`, label `scenario`; the
three slowest also have the label `slow`, so `ctest -LE slow` leaves them out). The wrapper writes
pages and a project into a temporary folder (kept when `STA_KEEP_SYNTHETIC` is set, the path is
printed) and stores the settings a mode needs through STA's own settings classes: Output defaults,
a batch through the stage Output needs, fill zones, oblique angles. The pages are drawn bars, so
the repository holds no scans. The recipe of each mode is in `src/app/checks/SyntheticRecipes.cpp`
and `SyntheticSettings.cpp`. `scenario_comic` needs WinRAR and is skipped without it (exit code 77).
Not registered, because they are measurements, diagnostics or need outside files: `--perf-timings`,
`--navigation-project`, `--manual-scenes`, `--spot-at-project`, `--content-box-probe`,
`--oblique-probe`, `--qt-translations`.

`test_access_isolation_checks` (`cmake/CheckTestAccessIsolation.cmake`, no build needed) fails when a
header names a test class as friend, when a production file includes a `*TestAccess.h`, or when a
`TestAccess` class is defined twice.

`project_output_probe <project> <output folder> <threads> <first> <end>` renders a range of pages
without the main window. Comparing its output between two builds, pixel by pixel, is how a change
is shown to leave the rendered pages untouched.

## Rules

- New logic comes with a check that runs from CTest without files from outside the repository.
- A check is never weakened to make it pass.
- Rendered output stays pixel-identical unless a visible change is intended.
