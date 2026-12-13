# Caches and memory in ScanTailor Alternative

Status: read from the source of build 1.0.101 (roadmap Phase 4). Nothing here was measured at run
time. Figures marked "estimate" come from counting buffers in the code. Sizes use MiB (1024 x 1024
bytes). Update this file in the same change that adds, removes or resizes a cache.

Paths are relative to `src/src/`. Line numbers are for 1.0.101.

## 1. Short answer: how much memory can STA use?

STA has no global memory limit. The in-memory caches have fixed budgets that add up to about
1.3 to 1.6 GiB, but the page-processing threads do not draw on a budget: each one allocates what
the page needs. Page processing therefore dominates.

    total = caches + (worker threads x memory per worker) + UI images + helper threads

| Machine, source scans | Caches | Batch run (all workers busy) | Interactive session |
|---|---|---|---|
| 16 GB, 8 threads, 600 dpi Letter, plain Color/Gray output | 1.5 GiB | about 5.3 GiB | about 4.6 GiB |
| 16 GB, 8 threads, 600 dpi, paper texture or offcut texture | 1.5 GiB | about 7.8 GiB | about 5.2 GiB |
| 16 GB, 8 threads, 600 dpi, Paper restoration on | 1.5 GiB | about 12.8 GiB | about 6.5 GiB |
| 8 GB, 4 threads, 600 dpi, plain Color/Gray output | 1.3 GiB | about 3.2 GiB | about 4.2 GiB |
| 8 GB, 4 threads, 600 dpi, paper texture or offcut texture | 1.3 GiB | about 4.4 GiB | about 4.8 GiB |
| 8 GB, 4 threads, 600 dpi, Paper restoration on | 1.3 GiB | about 6.9 GiB | about 6.0 GiB |
| 16 GB, 8 threads, 300 dpi, plain / texture / restoration | 1.5 GiB | 2.5 / 3.1 / 4.4 GiB | not computed |
| 8 GB, 4 threads, 300 dpi, plain / texture / restoration | 1.3 GiB | 1.8 / 2.1 / 2.7 GiB | not computed |

These are peaks, not averages, and they leave out the operating system, Qt itself, code and
fonts (about 150 to 300 MiB, not measured). The Paper restoration rows on the small PC come close
to all of the RAM. How they are derived is in sections 4 and 5.

## 2. In-memory caches

All budgets below are fixed in code unless the "Budget" column says otherwise. "Pressure" means
the Windows memory-load check described under cache 1.

| # | Cache | Where | Owner | Key | Budget | Eviction | Thread safety | Cleared on project close |
|---|---|---|---|---|---|---|---|---|
| 1 | Decoded images | `core/ImageLoader.cpp:52` | Namespace-level `QCache<QString, DecodedImage> decodedImages` | `<abs path>\|page=N` (raw file), `<abs path>\|page=N\|processing=<dpiX>,<dpiY>` (converted for processing); also written-through output, fill-edit, tone-base and paper-base TIFFs, thumbnail PNGs. Each entry stores file size and mtime and is dropped when they differ. | Derived from RAM, see below | LRU by cost (QCache); an entry larger than the budget is never inserted | `decodedMutex`; a generation counter drops results of reads that started before `clearCache`; `flights` map (mutex) shares one read among waiting threads | No. Only `ImageLoader::clearCache()` (Clear cache button, reload page) empties it. Closing a project only cancels prefetch. |
| 2 | Gray copy of the source | `core/FilterData.cpp:18` | Function-local static in `cachedGrayscale` | `QImage::cacheKey()` + dots per meter X and Y | `QCache(96 * 1024)` KiB = 96 MiB; an entry over 96 MiB is not stored | LRU by cost | Own static `QMutex`; conversion done outside the lock | No |
| 3 | Downscaled (200 dpi) image for views | `core/ImageViewBase.cpp:257` | Function-local static in `ImageViewBase::createDownscaledImage` | `QImage::cacheKey()` + dots per meter X and Y | `QCache(96 * 1024)` KiB = 96 MiB | LRU by cost | Own static `QMutex`; scaling done outside the lock | No |
| 4 | Original paper texture | `core/filters/output/PaperTexture.cpp:31` | Function-local static in `loadPaperTexture` | `paperTextureSignature`: version tag + path + size + mtime | `QCache(256 * 1024)` KiB = 256 MiB | LRU by cost | One static `QMutex` held for the whole load, so concurrent texture loads run one after another | No |
| 5 | Texture fitted to a page size | `core/filters/output/PaperTexture.cpp:57` | Function-local static in `fittedPaperTexture` | `QImage::cacheKey()` of the texture + target width x height | `QCache(64 * 1024)` KiB = 64 MiB | LRU by cost | Own `QMutex`; resize done outside the lock | No |
| 6 | `QPixmapCache` (Qt global) | `core/ThumbnailBase.cpp:103-118` | Qt; STA stores one scratch pixmap "ThumbnailBase::tempPixmap" | Fixed string | Qt default limit (10 MiB). `setCacheLimit` is never called (verified by search). Qt widgets use the same cache. | Qt's own | GUI thread only | No |
| 7 | Thumbnail pixmaps | `core/ThumbnailPixmapCache.cpp` (`Impl::m_items`, `m_editingThumbnails`) | `ThumbnailPixmapCache`, created per project by `Utils::createThumbnailCache` | `ImageId` (path + page) | `maxCachedPixmaps` = 40 (`core/Utils.cpp:83`), each at most quality x quality x 4 bytes (quality 100 to 1500 px, default 200). Plus up to 128 "editing" pixmaps (`ThumbnailPixmapCache.cpp:305`) that are not counted in the 40. | Oldest loaded item first (`removeExcessLocked`). Editing pixmaps over 128 are dropped unless their file is not yet written, so the limit is soft. | Own mutex `m_mutex`; loading on a dedicated `QThread`; pixmaps made on the GUI thread | Yes. The whole cache object is replaced in `MainWindow::switchToNewProject` |
| 8 | Page preview window | `app/PagePreviewWindow.h:89`, trimmed in `PagePreviewWindow::updateShown` | `PagePreviewWindow` (Ctrl+Shift+P) | Output file path | The pages from index-3 to index+3 (7 pages), each scaled to window size x device pixel ratio. Estimate: 8 MiB each at 1080p, 32 MiB at 4K. | Pages outside the window are erased in `updateShown`; `loaded()` inserts first and trims at the next page change, so a few more can exist briefly | GUI thread only; images scaled on the global Qt pool and handed back by queued call | Window-owned: freed when the window is destroyed |
| 9 | Fill zone editor working set | `core/filters/output/FillZoneEditor.h:181-196` | One `FillZoneEditor` per displayed page | Not a keyed cache. `m_baseImage`, `m_textureEvidence` (RGB32), `m_missingPaperMask`, `m_offcutArea` (gray), `m_paperBackground`, `m_texturePreview`, plus `FillPreviewState` (base, mask, evidence, canvas) on a static one-thread pool (`FillZoneEditor.cpp:892`). `m_paperLayers` is keyed by fill color. | None; sized by the page. Estimate: about 20 page-size buffers (20 P, see section 4), plus 1 P per distinct fill color in `m_paperLayers` | `m_paperLayers` is cleared only by `setPaperBackground` or when the editor is destroyed | GUI thread; preview jobs get copies and a revision counter | Freed when the view is replaced (page change, project close) |
| 10 | Tone preview | `core/filters/output/GrayscaleTonePreview.cpp:158` | `GrayscaleTonePreview`, owned by the Output view | Not keyed. Holds `m_base` (gray page), `m_background`, and per request the result, a downscaled image and a 256 px thumbnail. | None; sized by the page. Estimate: up to about 10 P. The downscaled image also goes through cache 3 and gets a new `cacheKey` on every slider step, so it fills cache 3 with entries that never hit. | Replaced on each request | Static one-thread pool; results passed under a mutex with a revision counter | Freed with the view |
| 11 | Per-page preview flags | `core/filters/output/Settings.h:154-155` | `output::Settings` | `PageId` | One bool or one `ColorParams` per page; a few hundred bytes each | Erased per page and cleared when a setting changes (`Settings.cpp:91,183,262-370`) | Settings mutex | Yes (settings object is replaced with the project) |
| 12 | Image view pixmaps | `core/ImageViewBase.h:334-351` | Each `ImageViewBase` | n/a | `m_image` (shared with cache 1 while it stays cached), `m_pixmap` (200 dpi downscale, a second copy as `QPixmap`), `m_hqPixmap` (viewport-sized, about 32 MiB at 4K) | Replaced when the image or zoom changes | GUI thread; the HQ build runs in `BackgroundExecutor` | Freed with the view |

Decoded-image budget (cache 1), quoted from `core/ImageLoader.cpp:76-92`:

    int budget = 384 * 1024;                       // KiB, default
    if (load >= 80 % || available < 1 GiB)          budget = 192 * 1024;
    else if (total >= 16 GiB && available >= 4 GiB) budget = 1024 * 1024;
    else if (total >= 8 GiB && available >= 3 GiB)  budget = 768 * 1024;

On other platforms than Windows the budget is always 384 MiB. The budget is re-read whenever a
page is loaded, so it shrinks when Windows reports memory pressure. Memory that the cache gives up
is not freed if a caller still holds the same `QImage` (images share their pixels), so the figure
is a budget for what the cache keeps alive, not a limit for pixel data in the process.

### Helper threads that hold images while they work

| Thread | Where | What it holds |
|---|---|---|
| Prefetch reader (1 thread, low priority) | `core/ImageLoader.cpp:54` | One page being decoded and converted: up to 8 P at the peak (raw 4 P plus prepared 4 P). It skips work when Windows reports 80 % load or under 1 GiB free. |
| Thumbnail loader (own `QThread`) and a static one-thread pool | `core/ThumbnailPixmapCache.cpp:97,328` | A full source page (up to 4 P) while a thumbnail is made |
| Fill preview pool (1 thread) | `core/filters/output/FillZoneEditor.cpp:892` | Copies of base, mask and evidence |
| Tone preview pool (1 thread) | `core/filters/output/GrayscaleTonePreview.cpp:158` | Result, downscale and thumbnail |
| Global Qt pool | `FillZoneEditor.cpp:255`, `PagePreviewWindow.cpp:85` | One scaled page per job |
| Comic book export (`idealThreadCount` threads) | `app/ComicBookExport.cpp:172` | One page per thread; runs as a separate job and also fills cache 1 |
| TIFF writer (up to 8 `std::thread` per large write) | `core/TiffWriter.cpp` | Compressed strips of the page being written: at most about the compressed file size |

## 3. Caches on disk

All of these live in `<output folder>/cache/`. None has a size limit. The Project Info dialog shows
sizes and has a Clear cache button.

| Folder | Content | Key (file name) | Written by | Stale-file rule | Cleared by |
|---|---|---|---|---|---|
| `thumbs/` | PNG thumbnail per page | `<base name>_<page>_<md5 of source path>_q<quality>.png`. No source size or mtime. | `ThumbnailPixmapCache::Impl::loadSaveThumbnail` | Never removed. A new quality setting writes a second set of files and leaves the old set. A changed source image keeps its old thumbnail unless the thumbnail is recreated explicitly. | Not by Clear cache (explicitly skipped in `OutputCleanup.cpp`) |
| `fill-edit/` | Clean page base for the Fill zones editor, TIFF plus `.json` stamp | `<sha256 of output path>-<sha256 of signature>.tif`; the signature covers output params, zones, params, source path/size/mtime/birth time, transform, content, DPM | `output::Task::process` (`Task.cpp:879-960`) | One file per page: older files with the same page prefix are deleted after a successful write | Clear cache |
| `paper-base/` | Solid grayscale base (paper restoration without texture) | Same scheme, "solid" signature | `Task.cpp:612-620` and, when the base is reusable, the fill-edit writer | Pruned by page prefix only in the second path (`Task.cpp:955-960`). The first path (`Task.cpp:614`) writes a new name for every parameter change and has no pruning. This is from reading the code; it was not tried. | Clear cache |
| `tone-base-v2/` (older builds: `tone-base*`) | Neutral gray base for the tone slider | Same scheme, neutral parameters | `Task.cpp:969-985` | One file per page: older files with the same prefix are deleted | Clear cache |
| `automask/` | Auto picture mask for mixed output | Output file name, one TIFF per page | `Task.cpp:810` | Overwritten in place; one per page | Clear cache |
| `speckles/` | Despeckle result | Output file name, one TIFF per page | `Task.cpp:818` | Overwritten in place; one per page | Clear cache |
| `predespeckle/` | Not written by this build. `Utils::predespeckleDir` exists and `OutputCleanup.cpp` still removes the folder. | n/a | nobody | Leftover from older builds | Clear cache |

Cache 1 also holds the decoded form of these files. Writing them goes through
`ImageLoader::invalidate` and `ImageLoader::cacheWrittenImage`, which put the written pixels in the
memory cache so the next read is free.

## 4. Memory per worker thread (page processing)

Page tasks run on `WorkerThreadPool` (`core/WorkerThreadPool.cpp:125-132`):

    threads = min(setting "batch_processing_threads" (default = idealThreadCount), idealThreadCount)

The default is every logical processor. In an interactive session one page task runs, plus one
render-ahead task (`MainWindow.cpp:2293-2297`), so two workers are busy at most. In a batch run
all N workers are busy.

Let P be the number of pixels of the page being output. A QImage in RGB32 costs 4 bytes per pixel
(4 P), gray costs 1 P, 1-bit costs P/8, and a float RGB OpenCV matrix costs 12 P. For a 600 dpi
Letter page P = 5100 x 6600 = 33.7 million pixels, so 1 P = 32.1 MiB. At 300 dpi, 1 P = 8.0 MiB.
The output page is assumed to be about the size of the source page.

Page buffers alive at the same time in `OutputGenerator` (Color/Gray mode, no dewarping,
`processWithoutDewarping` and `finishPage`, read from the code):

| Buffer | Size | Notes |
|---|---|---|
| Source image in `FilterData` | 4 P | May be the same pixels as a cache 1 entry, then not extra |
| Gray copy in `FilterData` | 1 P | Cache 2 holds it too |
| `m_inputGrayImage` / inverted copy | 0 to 1 P | A copy only for white-on-black input |
| `m_inputOrigImage` | 0 to 4 P | A copy (`invertPixels`) only for white-on-black input |
| `maybeNormalized` (working image) | 4 P | Released before the end of the function |
| `dst` (output page) | 4 P | Alive together with `maybeNormalized` while `drawOver` runs |
| Output tail (TIFF strips, thumbnail) | about 1 P | |
| Subtotal, "profile A" | about 15 P | Plain Color/Gray output |
| Offcut donor, offcut mask and area | 4 P + 2 P | Offcut texture |
| Paper texture blend: fitted texture, blend output, ink copy | 4 P + 4 P + up to 4 P | Texture is also in cache 5 if it fits in 64 MiB |
| Clean fill base kept for the editor (`retainCleanFillBase`) | 4 P | |
| Subtotal, "profile B" | about 25 P | Texture or offcut texture or a kept editing base |
| `restorePaper` (Paper restoration; `output/restoration/Restoration.cpp`) | 3 P (RGB888 copy) + 12 P (`x`, float) + 12 P (`blurred`, default radius 0.3) + 12 P (blend result) + masks, labels, distance map | The float blur step is the peak; blur is on by default (`blurRadius = .3`) |
| Subtotal, "profile C" | about 45 P | Paper restoration on (estimate; OpenCV may allocate more) |

Not counted: dewarping (`processWithDewarping`: warped copies of the page), Wiener filter (off by
default; its integral images cost 12 P), Sauvola/Wolf/Otsu binarization (integral images, about
12 P), color segmentation, debug images. A worker on those paths can need more than profile A.

Per-worker figures:

| | Profile A (about 15 P) | Profile B (about 25 P) | Profile C (about 45 P) |
|---|---|---|---|
| 600 dpi Letter, RGB source | 482 MiB | 803 MiB | 1,445 MiB |
| 300 dpi Letter, RGB source | 120 MiB | 201 MiB | 361 MiB |

## 5. The formula and the totals

    fixed caches = cache 1 + 96 (cache 2) + 96 (cache 3) + 256 + 64 (caches 4, 5) + 10 (QPixmapCache)
                   + thumbnails (about 26 at the default quality of 200 px; see section 6)
    Batch        = fixed caches + N x W
    Interactive  = fixed caches + preview window + 2 x W + UI images (30 P) + helper threads (30 P)

with W = per-worker memory from section 4 and N = number of worker threads.

Assumptions: 64-bit Windows; cache 1 at its top budget for the RAM size (1,024 MiB for 16 GB,
768 MiB for 8 GB, if enough RAM is free; 384 or 192 MiB otherwise); every cache full; every worker
at its peak at the same moment; source and output pages the same size; page preview window closed
for batch runs, open (4K: 221 MiB, 1080p: 55 MiB) for the interactive rows; thumbnail quality 200;
cache 1 counted in full although a worker's source image may be one of its entries (so the total
is slightly high). The "UI images" and "helper threads" values of 30 P each are rough upper
bounds: a displayed page in a Fill zones tab holds about 20 P (section 2, row 9), and helper threads
rarely overlap.

| | 16 GB, 8 threads | 8 GB, 4 threads |
|---|---|---|
| Fixed caches | 1,572 MiB (1.5 GiB) | 1,316 MiB (1.3 GiB) |
| Batch, profile A, 600 dpi | 1,572 + 8 x 482 = 5,424 MiB (5.3 GiB) | 1,316 + 4 x 482 = 3,242 MiB (3.2 GiB) |
| Batch, profile B, 600 dpi | 1,572 + 8 x 803 = 7,992 MiB (7.8 GiB) | 1,316 + 4 x 803 = 4,526 MiB (4.4 GiB) |
| Batch, profile C, 600 dpi | 1,572 + 8 x 1,445 = 13,128 MiB (12.8 GiB) | 1,316 + 4 x 1,445 = 7,094 MiB (6.9 GiB) |
| Interactive, profile A, 4K / 1080p | 4,682 MiB (4.6 GiB) | 4,260 MiB (4.2 GiB) |
| Interactive, profile B | 5,324 MiB (5.2 GiB) | 4,902 MiB (4.8 GiB) |
| Interactive, profile C | 6,608 MiB (6.5 GiB) | 6,186 MiB (6.0 GiB) |
| Batch, 300 dpi, A / B / C | 2.5 / 3.1 / 4.4 GiB | 1.8 / 2.1 / 2.7 GiB |

Reading the table: with Paper restoration, a 600 dpi color scan and the default of one thread
per logical processor, a 16 GB PC can run out of memory in a batch. The code reacts to a failed
allocation (`std::bad_alloc` is caught and sent to `OutOfMemoryHandler`), but the user's only
remedy today is to lower "batch processing threads" in Settings. A rule of thumb that follows
from the formula: at 600 dpi with Paper restoration, allow about 1.5 GiB per thread.

## 6. Findings

### Caches with no bound

1. `FillZoneEditor::m_paperLayers` (`FillZoneEditor.h:185`, filled in `paperLayer`,
   `FillZoneEditor.cpp:834-852`): one page-size RGB32 image (4 P) per distinct fill color, with no
   count or byte limit. It is released only when the background changes or the editor closes. In
   practice the number of colors a user tries is small, but a session that tries 20 colors on a
   600 dpi page holds 2.5 GiB.
2. Disk: no folder has a byte limit. The unpruned ones are `thumbs/` (old quality sets stay),
   and `paper-base/` through the first writer (every parameter change leaves one more file, 1 P
   each when compressed). The rest keep one file per page.
3. Soft limit: the 128 "editing" thumbnail pixmaps (`ThumbnailPixmapCache.cpp:305`) are in
   addition to the 40 in the main cache and are kept when their file is not yet written. At the
   maximum thumbnail quality of 1500 px the thumbnail memory is up to 168 x 8.6 MiB = 1.4 GiB
   (default quality 200 px: about 26 MiB). Settings allows 100 to 1500 px
   (`app/SettingsDialog.ui`).

### The same image held more than once

1. Source page: cache 1 (raw entry and the converted "processing" entry), cache 2 (gray copy, 1 P
   of 4 P), cache 3 (200 dpi QImage), and the view's `m_pixmap` (200 dpi QPixmap). The raw and
   processing entries are normally merged (`loadForProcessing` removes the raw entry), but a
   thumbnail or a Comic book export that loads the same file later puts the raw entry back, so both
   can exist.
2. Thumbnails: the PNG is decoded into cache 1 (`loadSaveThumbnail` calls `ImageLoader::load`),
   held as a QPixmap in cache 7, and for edited pages a third time as the QImage captured by the
   750 ms save timer. The decoded entries are small, but making a thumbnail loads the full source
   page through `ImageLoader::load(ImageId)`, which stores the raw page in cache 1. Scrolling the
   thumbnail list therefore pushes pages the worker will need out of the cache.
3. Written files: `cacheWrittenImage` puts a written TIFF in cache 1 while the Fill zone editor holds
   the same pixels. That is shared (no extra bytes) until something reloads the file from disk, which
   then creates a second copy.
4. Page preview window (cache 8): the scaled page and, through `ImageLoader::load(path)`, the full
   output image in cache 1.
5. Three caches are keyed on `QImage::cacheKey()` (caches 2, 3, 5). A key changes whenever the
   image is modified or detached, so these hit only while the same image object is passed around,
   and entries of images no longer in use stay until pushed out. The tone preview (cache 10)
   creates a new key per slider step and fills cache 3 with entries that cannot be used again.

### Other notes

* Closing a project does not empty caches 1 to 5 (up to about 1.5 GiB stays allocated until the
  program exits or something evicts it). Only the thumbnail cache and per-page views go away.
* Cache 1's budget is dynamic and Windows-only; every other budget is a compile-time constant that
  does not look at the amount of RAM.
* The batch thread count defaults to all logical processors with no regard for RAM. A rule that
  limits the thread count by the expected per-worker memory would turn this document's formula
  into code; that is a product decision and is not part of this document.
* OpenCV keeps no buffers between calls (no static `cv::Mat` or UMat pool was found); its
  thread count is the OpenCV default except in `ProjectOutputProbe`.
* `output::Task.cpp:283` holds a static table of page locks. It is a lock table, not a cache.

## 7. Keeping this document right

When a cache is added or a budget changes, change its row in section 2 or 3, the fixed-cache sum
in section 5, and the totals. A search that finds the in-memory caches again:

    grep -rnE "QCache|QPixmapCache|QHash<QString, QImage>|std::map<.*QImage" src

Open measurements that would turn the estimates into facts: peak working set of one worker for
each profile (Performance Monitor "Private Bytes" during a batch of one page), and
`ImageLoader::cacheBudgetMiB()` on a real 8 GB PC (already printed by `HomeScreenChecks`).
