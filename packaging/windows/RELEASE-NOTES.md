# ScanTailor Alternative 1.0.122

ScanTailor Alternative (STA) is based on ScanTailor Advanced. This file lists every change made
since ScanTailor Alternative 1.0.4, in the order the versions came out (1.0.5, 1.0.6, …); the
numbered sections below are those changes, newest last. The version is shown in the title bar
and the About box.

Projects keep the ScanTailor Advanced file format. STA adds a few elements that other versions
ignore; "What changes in your files" at the end lists them.

**Requires 64-bit Windows 10 or 11.** Windows 7 and 8 are not supported: STA is built on Qt 6,
which needs Windows 10. On Windows 7 it stops at once with "The procedure entry point
CreateDXGIFactory2 could not be located in the DLL dxgi.dll". Unzip anywhere and run
`scantailor.exe`; nothing is installed. Settings are kept in the `config` folder next to it.

## 1. Frame view in Deskew

The Deskew options have a **View** switch: **Grid** (the usual view) and
**Frame**. Press **F** for Frame and **G** for Grid while Deskew is shown.

- **Frame** shows the page as scanned, with a blue frame and grid you place on
  the text block. The **top edge** along a text line sets the **rotation**, and
  the **sides** along the column edges set the **oblique**.
- The two top corners and the bottom-left corner move freely. The bottom-right
  corner moves the bottom edge and keeps it parallel to the top.
- Dragging sets Deskew and Oblique to Manual, as the existing handles do.
- **The frame is saved per page** in the project. It comes back after other
  stages, other pages, and a save and reopen. Apply To… copies angles only.
- **Default Parameters › Deskew › Open in Frame view** sets the starting view.
  A view chosen with the buttons or F/G lasts for the session.
- **New in this build:** a page without a stored frame shows its frame on the
  text block, not in the middle of the page. After Auto deskew or Auto oblique
  you can see straight away whether the frame's sides run along the column
  edges.

## 2. Automatic oblique, rewritten

- **Measured from the column edges only:** per row, STA takes the first and
  last ink next to a margin or gutter. It then keeps the lean at which these
  edges line up most sharply.
- **Pictures don't count.** Illustrations, rules and shading have no such
  gaps inside them, so their strokes can't pull the estimate. A page is left
  at 0 when no lean sharpens its edges by at least 8%.
- **Measured once, like STA's other Auto settings.** The oblique is measured
  when you ask for it:
  - Auto in Deskew with automatic oblique ticked;
  - Oblique mode › Auto;
  - Auto deskew or Auto oblique in Select Content, including Apply To;
  - new pages with automatic oblique on.

  After that the stored value is used on every visit and every batch run. It
  is only measured again when you press Auto again, or when the page's
  orientation or split changes.
- **Oblique mode › Auto works with Deskew on Manual.** It measures at your
  manual rotation.
- The **Automatic oblique correction** checkbox still sets the default for new
  pages and for pages with Deskew on Auto.

Measured on .44 Western page 14 at your rotation: −0.85°, against −0.91° set
by hand. The original method's results did not follow the column lean.

**Fix:** if a page had no Deskew settings yet when Auto deskew was requested,
STA could fill in the default settings first. That left the oblique on Manual
unless Default Parameters had automatic oblique on. The request is now kept
until the page's settings are saved.

## 3. Hotkeys

- **Ctrl+1 … Ctrl+6** go to the six stages: Fix Orientation, Split Pages,
  Deskew, Select Content, Margins, Output. The old single-letter keys (O, E,
  N, V, K, P) still work.
- **Output tabs:** Ctrl+1 … Ctrl+5 used to switch Output's tabs. They now go to
  the stages, so use **Alt+1 … Alt+5** for the tabs, which already worked
  before.
- **Select Content**, applied to the content box from its center, 10 scan
  pixels per press:

  | Key | Content box |
  |---|---|
  | **[** | narrower |
  | **]** | wider |
  | **Shift+[** | lower |
  | **Shift+]** | higher |

  - The box stays inside the page.
  - Each press is saved like a drag, so the content box becomes Manual.
  - The keys do nothing while you type in a text or number box.
- In **Output**, [ and ] still lighten and darken the grayscale page.

## 4. Deskew from Select Content

Select Content has a new **Deskew** section, so you don't have to go back to the
Deskew stage:

| Button | Key | Does |
|---|---|---|
| **Auto deskew** | Ctrl+Shift+A | Detects rotation and oblique, as Auto in Deskew with automatic oblique |
| **Auto oblique** | Ctrl+Shift+O | Keeps the rotation and detects the oblique |
| **Reset** | Ctrl+Shift+R | Sets rotation and oblique to 0 (Manual) and removes the page's frame |

- **Detect the content box again** is on by default. After the change, the
  content box is set to Auto and detected again, as if you pressed Auto. Turn it
  off to keep a content box you placed by hand.
- **Apply To…** opens a menu with the three actions. Each one then asks which
  pages to apply it to, as the other Apply To dialogs do.
- The buttons set the same values as the Deskew stage, so the output is what
  you would get by doing the steps by hand.

## 5. Fill Zones: fill outside a rectangle, remove the zone you just made

In Output › Fill Zones:

- **Ctrl+Shift-drag** a rectangle, starting outside any fill zone. Everything
  on the page *outside* the rectangle becomes one fill zone, so all four
  margins are filled in one go. Before, that took four zones and Join.
  - While you drag, the area that will be filled is shaded.
  - The result is an ordinary fill zone with a hole. It takes the current fill
    settings, and you can edit, save as a preset or delete it like any other.
  - Starting the drag **on** an existing zone still copies that zone, as
    before.
- **Esc, Del or Backspace right after creating a fill zone removes it.** This
  works for every way of making a zone: polygon, rectangle, inverse rectangle,
  Alt-drag texture, Ctrl-click spot, copies and a one-zone preset.
  - It removes only the zone you just made. After any other click or edit, Esc
    does nothing and Del deletes the zone under the mouse, as before.
  - Esc still cancels a polygon or rectangle you are still drawing.
  - Del no longer deletes the zone under the mouse in the moment right after
    you create a zone; it removes the new zone instead.
- The hint line under the Fill Presets bar now lists **Ctrl+Shift-drag: fill
  outside rectangle**. Its tooltip and the status bar explain both additions.

## 6. Alt-drag gives a full texture; page counts in the size filter

- **Alt-drag in Fill Zones now makes a full texture fill.** STA still finds
  clean paper in the margins by itself, but now copies it as it is, as if you
  had chosen it with *Texture fill: select source area…*. Before, Alt-drag made
  a "grain only" fill: one even paper tone with only the fine grain of the
  sample, which could look like a solid fill.
  - The Ctrl-click spot repair still uses grain only. For presets, see 7.
  - Zones you made earlier keep the kind of texture they have.
- **The thumbnail filter counts are updated at once** after you remove or
  insert pages. Before, "All pages (132 pages)" stayed at the old number
  until the sort order changed.

## 7. Better automatic paper samples; presets keep their texture kind

When STA picks the paper to copy by itself (Alt-drag, Ctrl-click spots,
texture presets, and pages that got a preset through Apply To), it now picks
larger, cleaner samples:

- **Margin zones take paper from the margins.** Before, STA took paper close
  to the middle of the zone. For a margin zone that is the middle of the page,
  so it used thin 2–4 mm slivers between the columns and lines. A texture
  built from those looked like a tiny texture stretched over the margins.
- **Margins that shade lighter or darker** across the page no longer rule out
  margin paper. Ink, spots and stains are recognized against the paper around
  them.
- **Long margin strips** (up to 20 × 160 mm) are tried. Samples whose tone
  shades from one end to the other are skipped, so blotches are not copied.
- **Extra samples are at least three quarters as wide as the best one.** The
  narrowest sample sets the size of the texture patches, so slivers no longer
  make the whole texture fine and smeary.
- **Presets keep their texture kind.** A preset saved from a zone with full
  texture (a source you chose, or an Alt-drag zone) gives full texture on every
  page you apply it to. A preset saved from a grain-only zone stays grain only.
  On each page STA still finds that page’s own paper.

On Thrilling Ranch Stories pages 37–43, a margin preset now takes strips of
4–12 mm by 24–120 mm from the side margins, and looks close to a large sample
chosen by hand. A few small darker spots can still appear (page 40).

## 8. Automatic texture never samples the offcut

With *Fill offcut from surrounding paper* off, the offcut (the strip outside
the scan after deskew and cropping) is one flat color. The paper search could
take that flat strip as perfectly even paper. The texture builder then spread
the flat patches over the zone: flat color with islands of paper. Turning
*Fill offcut from surrounding paper* on hid the problem.

The search now always knows where the offcut is, in the Fill Zones editor and
at export, so it only samples scanned paper. The fill itself is drawn as
before.

- A zone that already has stored samples keeps them. *Regenerate texture* only
  makes a new random pattern from the same samples. To get new samples, delete
  the zone and apply the preset again, or choose a source by hand.
- Pages that got the preset through Apply To find their samples again at
  export, so they are fixed on the next export.
- Not for dewarped pages: there the search gets no offcut area yet.

On Big-Book Western page 9 (page-011) the margins no longer show flat color
with paper islands. The filled margins come out a little darker than the paper
next to them, so the zone edge can show as a slight tone step. Section 9
fixes that.

## 9. Full texture keeps the page tone

A full-texture fill that copies paper from more than one sample used to take
its color partly from the extra samples. STA matches a fill to the paper
around it by comparing with the first sample only, so a darker extra sample
made the whole fill darker. On Big-Book Western page 13 the margins came out
about 12–19 levels too dark and orange, as a frame around the text, and other
pages got darker bars.

Extra samples now get the first sample’s average color before the texture is
built. They keep their own mottling and fibres. Grain-only fills already
worked this way.

- This changes the output of every full-texture zone with more than one
  sample, including zones already in your projects, on the next export or
  visit. Zones with one sample, and grain-only zones, are unchanged.
- On page 13 the filled margins now come out within 1–3 levels of the
  original margins. Page 23’s side margins come out lighter too.

## 10. Output tab: fill preset keys; torn corners; Filling Apply To

- **Fill preset keys in the Output tab.** Press **1 … 5** in the Output tab to
  apply that fill preset to the current page, as *Apply To* does. STA finds the
  paper for texture presets on the page itself when it shows the result.
  - **Esc, Del or Backspace** right after removes the preset again. A second
    press, or the same keys after you switch tabs, do nothing.
  - Pressing the same key twice does not apply the preset twice; the status
    bar says it is already applied.
  - A texture preset on a page that is not in Color mode is skipped, with a
    message in the status bar.
  - In the Fill Zones tab the keys work as before.
- **Torn corners keep the paper tone.** Where a piece of the page is missing,
  the scan shows the white scanner lid, with a light rim of torn fibres. A
  texture fill over it used to come out lighter there, because STA took the
  light rim as paper tone. On tinted paper, light neutral pixels and a 2.5 mm
  rim around them are now ignored when matching the tone. On Big-Book page 9
  the torn top-right corner now matches the margin next to it. White paper is
  unchanged.
- **Filling › Apply To opened twice.** After any change in the Output options,
  one click opened two Apply To windows, so the window seemed to come back
  after applying. It now opens once.

## 11. More authentic paper texture (1.0.5)

Texture fills copy small patches of a paper sample. Paper next to text often
carries show-through (text from the back of the sheet) and sometimes a stray
printed mark. The fill used to copy those too, so a margin filled from such a
sample showed rows of faint gray ghost text (Big-Book Western page 16, where
the sample is the paper beside the “Chapter III” heading).

Every sample is now cleaned before the texture is built:

- **Printed marks** (a letter, a quotation mark) larger than a paper fleck are
  replaced by the paper around them, with grain taken from clean paper
  nearby. Small flecks stay; they belong to real paper.
- **Show-through** on tinted paper is grayer than the paper itself. Pixels that
  are both grayer and darker than the paper around them get the paper’s
  brightness and warmth back.
- **Rows of show-through** are evened out when the sample is wide enough to
  tell them from grain.
- **Patches are mirrored at random**, so a small sample repeats less visibly.

On page 16 the ghost-text rows are gone. In tests the cleaned texture keeps
about 96% of the paper grain of a clean sample. Margin tones on Big-Book pages
11, 13, 22 and 23 change by 1–4 levels.

A sample from the margins is still the best choice: margins have no
show-through, because the back of the sheet is blank there as well.

**Pages with texture fills render again once.** STA keeps a version tag of the
texture code with each output. It had not changed since 1.0.4, so pages
rendered by an earlier build could keep their old texture. The tag is
new, so each page with a texture fill renders once more with 1.0.5. This also
brings in the fixes from sections 8–10 on pages rendered before them.

## 12. Deskew: triple-click resets a value (new in 1.0.6)

- **Triple-click** in the rotation box sets it to the deskew angle of your
  Default Parameters (normally 0.00°). Triple-click in the Oblique box sets it
  to 0.00°.
- The reset counts as a value you set: like typing it, it sets the page to
  Manual. A double click alone still only selects the text.
- The boxes’ tooltips mention it.

## 13. Deskew Frame view shows the deskewed page (new in 1.0.7)

Frame view used to show the page as scanned, so a deskew set in Grid view
seemed to be undone when you switched views. It now follows the usual order:
straighten first, then correct slanting columns.

- Frame view shows the page **with the rotation applied but without the
  oblique**. With Oblique at 0 it looks the same as Grid view.
- The frame's top edge lies level. Its sides lean by the oblique, so you can
  lay them along slanting columns (as on page 33).
- **Bottom corners** change only the oblique.
- **Top corners** change only the rotation: the sides turn with the top edge.
  When you let go, the page is redrawn at the new rotation and the frame is
  level again. (The page doesn't turn while you drag, so it doesn't move under
  the mouse.)
- A rotation typed in the box, set with Ctrl+wheel or found by Auto also
  redraws the page in Frame view.
- Stored frames and output are unchanged; only what the view shows changed.

## 14. Fixes (new in 1.0.7)

- **Handles that stopped responding.** After a Ctrl, Shift or Alt key was let
  go (Ctrl+wheel, Ctrl+S, Ctrl+3 …), Qt 6 still reported it as held, so the
  drag handles ignored plain clicks until the next key press. This affected the
  Deskew frame and arcs, Select Content and Margins, and Shift-drag / Ctrl+Shift-drag
  in the zone editors. The handles now take the keys from the mouse click.
- **"Delete all fill zones from this page" doing nothing.** A single click on
  the page in the Fill Zone tab starts a polygon zone. While that zone was still
  open, "Delete all fill zones from this page" and "Add" in the Fill Zone
  operations menu were ignored. They now close the unfinished zone (as Esc
  does) and then run.

## 15. Interface polish from the UI audit (new in 1.0.8)

**Deskew panel.** Two rows, Rotation and Oblique, each with Auto/Manual and an
"Angle (°):" box. The "Automatic oblique correction" checkbox is gone: it
repeated the Oblique buttons and also changed Default parameters for every
project. Pressing rotation Auto still measures the oblique when the page's
Oblique is on Auto. The top-edge option now reads "Auto rotation (all pages):
Measure from top page edge" (the tooltip explains when to use it for book scans).

**Apply Deskew** says what it copies, e.g. "Rotation: Auto (each page measures
its own angle)" or "Rotation: −1,00° (Manual)".

**Home screen.** A card with the version, "New project…" and "Open project…"
buttons, your recent projects with their folder, and a reminder that you can drop
a .ScanTailor file onto the window.

**Everywhere:**
- Radio buttons are round again (unselected ones looked like checkboxes).
- One spelling for the Apply action, "Apply to…", and one "…" in menus and buttons.
- Trim fields are labeled Top, Bottom, Left and Right, in pixels; the section is "Trim scan".
- Margin fields show their unit (mm, px, cm or in, from Tools > Units).
- Margins: Source DPI has its own row; "Fix all…" is now "Fix DPI…";
  "Match size to all pages" has a full-width row (it was cut off).
- Guides Help shows bullets instead of empty boxes and is easier to read.
- Output: "Lighter" and "Darker" (the [ and ] keys are in the tooltips);
  the Output Resolution box shows its value in full.
- Disabled options say why: Image Preparation, Replace Background, Fill offcut
  from surrounding paper, and Selected pages in every Apply dialog.
- The ▶ next to a stage explains what it does when you hover over it.
- Grammar and wording fixes in Settings, About, New Project, Remove pages and
  the out-of-memory dialog.

Translations: changed English texts show in English until the translation
files are updated.

## 16. New home screen (new in 1.0.9)

The screen you see when no project is open:

- **Recent projects** in a sidebar on the left: the project name, its folder,
  and when the project file was last saved ("16:28", "Yesterday", "9 Nov").
  The most recent one is highlighted. **Clear list** empties the list after a
  confirmation; the project files themselves are not touched.
- On the right, a drawing of a loupe over an old printed page, the program
  name, and the **New project…** and **Open project…** buttons.
- It follows the color scheme: light and dark both have their own colors.
- Fixed: in 1.0.8 the two buttons read "New project???" and "Open project???".

## 17. Margins DPI fields and Deskew angle boxes (new in 1.0.10)

**Margins, Source DPI.** The two number fields are for a DPI that isn't in the
list. They now show only when you choose **Custom** in the Source DPI list, sit
lined up under the list, and explain themselves in a tooltip. A value you type
takes effect at once: before, the fields jumped back to the old value and the
new DPI only showed after switching stages, because the thumbnail list kept
its own copy of the page's DPI.

**Deskew.** The two angle boxes now match: same width (under their Auto button),
both right-aligned, both with "°", and labeled "Angle:".

## 18. Output tabs and Margins alignment (new in 1.0.11)

- **Picture Zones** and **Despeckling** are grayed out when the Output mode
  can't use them (Picture Zones needs Mixed; Despeckling needs Black and White
  or Mixed). Hover over the tab to see why. Before, they opened onto a large
  warning box. If one of them was the tab you used last, the Output tab opens
  instead, and Alt+1…5 skip grayed-out tabs.
- **Margins, Alignment:** the "Match size to all pages" button is gone. It did
  exactly what ticking "Match size with other pages" and then Apply to… with
  All pages does; the checkbox's tooltip now says so.

## 19. Shorter Output panel (new in 1.0.12)

**Image Preparation** (equalize illumination) and **Color Operations** (Wiener
denoiser, posterize) are rarely needed for magazine scans, so they now start
collapsed. This happens once, the first time 1.0.12 opens the Output stage;
if you open either section afterwards, it stays open as before. Their settings
are unchanged.

## 20. Home screen centered (new in 1.0.13)

The recent-projects list is now a card next to the title block, and the two
sit together in the middle of the window at a fixed size, so the screen looks
the same in a small window and full screen. The list shows up to 10 projects
(STA now remembers 10 instead of 7).

## 21. Dewarping fixes (new in 1.0.14)

- **No more texture-fill error with dewarping.** Texture fills take their paper
  sample from the margins, and dewarping could move that sample off the page
  ("Texture fill: the sample must lie inside the output page"). Now a sample
  that lands off the page is dropped and STA searches the margins for paper
  instead, as automatic fills already do. Without dewarping nothing changes.
- **Changes show at once.** Choosing Off, Auto, Marginal or Manual re-renders
  the page right away and keeps you on the tab you're on. Before, Off and Manual
  only changed a label until you left the tab, and Auto jumped to Output.
- **Reset dewarping** (new button in the Dewarping section): turns dewarping
  off for the page and forgets its grid and depth perception. The Dewarping tab
  then shows a straight grid (no correction); choose Auto for a fresh one.

## 22. Dewarping tool bar, one look for tab bars, home screen photo (new in 1.0.15)

**Dewarping tool bar.** All dewarping settings now sit in a bar on the
Dewarping tab (Alt+4), right above the page:
Mode (Off / Auto / Marginal / Manual) · Depth slider · Post deskew · Reset ·
View (Grid / Result) · Apply to…, with editing hints underneath.
- **View: Result** shows the dewarped page on the same tab, so you can judge
  a setting without switching to Output. **Grid** shows the scan with the
  curves you can drag.
- Moving Depth updates the grid while you drag; the page is re-rendered when
  you let go.
- The Dewarping and Depth Perception sections are gone from the side panel.

**One look for tab bars.** The Fill Zones bar and the Dewarping bar are built
from the same component: same height, button style, button groups and hint
line. The Fill Zones caption now reads "Presets".

**Home screen photo.** The loupe drawing is replaced by the newsstand photo.
It is a still; the build plays an animated GIF if one is added later.

## 23. Animated home screen photo (new in 1.0.16)

The newsstand photo on the home screen is now the animated GIF (the tablet's
glow flickers; 10 frames, looping). It is built into the program, adding
about 2.8 MB to scantailor.exe. The still stays inside as a fallback.

## 24. Texture fills survive geometry changes; slimmer margin fields (new in 1.0.17)

- **No more "Texture fill: the sample must lie inside the output page".**
  When a page's geometry changes (rotation, oblique, crop, dewarping), a texture
  fill's paper sample can end up outside the output page. Before 1.0.17 the page
  then failed to render (outside dewarping). Now such a sample is dropped and
  STA searches the margins for paper instead, as automatic fills do. Samples
  that are still on the page are used exactly as before. (Big-Book page 18 with
  oblique 0 now renders.)
- **Margins:** the fields no longer show the unit (the status bar shows it) and
  are narrower.

## 25. Texture fills match the paper around them; one Apply To window (new in 1.0.18)

- **Texture fills no longer bring back what they cover.** A texture fill used to
  measure the paper tone under the zone as well as around it, and followed it
  closely. Whatever the zone covered (tanned page edges, mild stains,
  show-through) came back as soft blotches. Where the output page is larger than
  the scan, the darkest edge color spread over the added margin. Now the tone
  comes from the paper just outside the zone, blended smoothly across it, so a
  frame zone gets the tone of the paper around the text block. Paper beside the
  zone only counts if it has the paper's color cast, so a gray picture or ad
  next to a zone does not turn the fill gray. A zone with no usable paper around
  it still uses the paper under it, as before. Torn corners and "Fill offcut
  from surrounding paper" are unchanged.
  - Frontier Stories page 27: the dark corners and the dark band along the
    bottom are gone; the margins are even.
  - Your own sample, an automatic sample and grain only now all give even
    margins on that page, so a tight margin with little clean paper matters less.
- **Output Resolution and Dewarping:** *Apply to…* opened two windows after you
  had changed pages (the old window with the DPI box, then the new one). It now
  opens one. The same fault was fixed for Filling in 1.0.4.

## 26. Automatic texture samples match the paper being filled (new in 1.0.19)

- **Automatic samples come from paper like the area you fill.** The automatic
  search (presets, Alt-drag, Ctrl-click spots, and samples that fell off the page)
  compared candidates with the paper of the whole page and strongly preferred big
  samples. On a page with a blank area in the middle, that area won, even when
  the zone covers margins that are darker (tanned) than the middle. The filled
  margins then came out lighter than the page's own margins, with a visible edge.
  Now candidates are compared with the paper in and just around the zone, and a
  close color match counts for more than size.
  - Frontier Stories page 23 (Text preset): the search now picks samples from the
    left and bottom margins instead of the blank area above the illustration.
    The filled margins match the scan's margins (bottom 225/152/109, scan
    223/152/110; 1.0.18 gave 239/190/151), and the light frame is gone.
- **Why Output renders again after Fill Zones:** the Fill Zones tab shows a
  screen-sized preview; the full-resolution texture is first made when you go
  back to Output. Fixed in 1.0.20 (section 27).

## 27. Output opens at once after Fill Zones edits (new in 1.0.20)

- After you edit fills in the Fill Zones tab and pause for 0.8 seconds, STA
  makes the final page for Output in the background (the same work Output would
  do, including writing the output file). When you then switch to Output, the
  page is already there and only needs loading.
  - Frontier Stories pages 27, 23 and 11, measured offscreen on the test machine:
    Output opens in about 140 to 160 ms after the background work (1.0.21; the
    110 ms given for 1.0.20 was a tab switch that showed the old page), against
    1.5 to 4.9 s when Output has to make the page itself.
- Each new edit stops the background work and starts the wait again. Leaving
  Fill Zones, going to another page, batch processing and closing the project
  stop it too. If you switch to Output while it is still running, Output waits
  for it and uses its result.
- In grayscale (Paper) mode nothing changes: there STA already updated the page
  after each fill edit.
- The background work uses the processor while you pause; on a slow machine the
  Fill Zones preview may react a little slower during that time.

## 28. Output shows your fill edits again; Solid or Textured for new zones (new in 1.0.21)

- **Fixed (1.0.20 bug):** after a fill edit in Fill Zones, the Output tab could
  keep showing the page from before the edit. The output file itself was right;
  the background work made the stored output current, so switching to Output did
  not reload the view. Now the view reloads from the new file when you leave
  Fill Zones.
- **New zones: Solid | Textured** in the Fill Zones bar. It decides what zones
  you draw get: click (polygon), Shift-drag (rectangle) and Ctrl+Shift-drag
  (everything outside a rectangle).
  - **Textured** (the default): in Color mode, a texture of paper found
    automatically, as with Alt-drag. If the previous zone's texture sample
    carries over (one you picked by hand), it is kept, as before.
  - **Solid:** a solid fill in the default fill color (normally white).
  - In Color to grayscale, Mixed and Black and White modes the toggle is grayed
    out and new zones are solid, so Ctrl+Shift-drag gives a white fill there.
  - Your choice is remembered. Alt-drag (always textured) and Ctrl-click spots
    are unchanged.

## 29. Fill Zones bar keeps its buttons (new in 1.0.22)

- **Fixed:** after you added or deleted a fill preset, the buttons in the Fill
  Zones bar disappeared and only the hint line stayed. The bar measured its
  button row while the old buttons were still being removed, and sized itself
  wrongly. This had been possible since 1.0.15.

## 30. Compact Output tab bars (new in 1.0.23)

- The Fill Zones and Dewarping bars now have the same height, and both are
  lower: less space above the buttons, buttons a little lower. At the default
  font both bars are 52 pixels; the Fill Zones bar was 65.

## 31. Alt-drag removed (new in 1.0.24)

- **Alt-drag no longer makes a texture repair.** Use **New zones: Textured**
  and Shift-drag instead: in Color mode that makes the same automatic texture
  (paper found on the page, copied as it is). An Alt+click now does what a plain
  click does. The hint line and status bar no longer mention Alt-drag.
- Earlier sections that describe Alt-drag (sections 5, 6, 7, 26 and 28, and the Tested list) refer to
  builds before 1.0.24.

## 32. Small repairs match the paper around them (new in 1.0.25)

- **Fixed:** a small texture fill over a speck could turn into a darker disc or
  a gray patch (Frontier Stories page 23). Its paper sample, carried over from
  an earlier zone, came from the darker, tanned top margin. STA only accepted
  paper around the zone that looked like the sample, so it rejected the real
  paper there and kept the sample's color, or took the gray of the speck's
  edge. Now STA first measures the paper around the zone and matches the fill
  to that. A sample of clearly different paper (half or twice as bright) still
  keeps its own tone, as before.

## 33. Selected options keep their shape (new in 1.0.26)

- **Fixed:** in the Split Pages and Select Content **Apply to** windows, the
  selected option flickered when the mouse moved over it. A selected radio
  button had two looks: a round dot, and a blue box drawn when the mouse was
  over it or it had keyboard focus. The Deskew window seemed fine only because
  its selected option starts with keyboard focus, so it showed the box all the
  time. A selected radio button is now always round; hover and keyboard focus
  add a blue ring around it. This applies to every window, in the light and
  the dark color scheme.

## 34. Pages appear sharp at once (new in 1.0.27)

- **Fixed:** a page first appeared as a rough preview and changed to the sharp
  picture a moment later. This was most visible on large illustrations, whose
  halftone dots changed texture. STA now draws the sharp picture straight
  away, so a page no longer changes after it appears.
- **Faster:** the sharp picture took about 220 ms after you turned to a page
  that was already rendered (Big-Book Western v15 n04, copy, at fit-to-window).
  Now it takes about 50 ms. About 160 ms of the old delay was a timer that
  every repaint restarted. Most of what is left is reading the finished page
  from disk; drawing it takes about 10 ms.
- While you drag (panning a zoomed page, moving a box), STA still shows the
  quick preview if the sharp picture would make the view lag behind the mouse.

## 35. Mouse wheel turns pages; Ctrl+wheel zooms (new in 1.0.27)

- **The mouse wheel turns pages.** Over the page or over the thumbnails, one
  wheel step goes to the next or previous page, like PgDown and PgUp. Touchpad
  scrolling adds up small steps until they make one page.
- **Ctrl+wheel zooms** the page, as in web browsers (+ and - still work too).
- **Deskew: Alt+wheel rotates** the page (Alt+Shift+wheel in finer steps). It
  was Ctrl+wheel, which now zooms as in every other stage.
- Controls in the page area that use the wheel themselves (spin boxes,
  drop-down lists) keep it. Alt+wheel over the thumbnails still resizes them.
- The hint lines in the status bar and under the thumbnails say this.

## 36. Faster page turning in Output (new in 1.0.28)

- **Faster:** turning to a page that is already rendered now takes about 30 ms
  from the key press or wheel step to the sharp page on screen (Big-Book
  Western v15 n04, copy). 1.0.27 took about 60 ms, 1.0.26 about 220 ms.
- STA already loads the next page in your paging direction in the background,
  and that works: the finished page, its tone base and paper base were all
  ready in memory. The time went into building the quick 200 DPI preview of
  every page (about 20 ms), which 1.0.27 no longer shows. STA now builds that
  preview only if it is needed, while dragging a zoomed page.

## 37. Fill Zones show the background paper (new in 1.0.29)

- **Fixed:** with background replacement on, solid fill zones looked white in
  the Fill Zones view and in the page's thumbnail, while the finished page
  shows the background paper there. The white thumbnail then stayed in the
  thumbnail list, even after switching to the Output tab or another page.
  STA finishes a page by blending the background over it after the fills, so a
  white fill becomes background paper. The Fill Zones view and its thumbnail
  now draw solid fills the same way.
- This applies to any solid fill color (the color blended with the
  background, as in the output). As in the output, it applies only in Color
  to grayscale with Convert paper to grayscale on.
- The first time a fill color is shown on a page, STA prepares its paper
  picture once (a fraction of a second).

## 38. Window size and recent projects (new in 1.0.30)

- **Fixed:** a window placed on half of the screen came back wider after a
  restart, with the thumbnails off the right edge. Opening a project shows the
  side panels, and the window grew by their width (about 300 pixels). The
  side panels now take their room from the page area, and the window keeps
  its size.
- **Fixed:** a window that would start partly off screen (for instance after
  the taskbar moved) is moved back onto the screen, and made smaller if it
  does not fit.
- **Fixed:** the recent projects list showed some projects twice. A project
  opened by double-click or drag and drop was stored as D:\Scans\..., the
  same project opened in STA as D:/Scans/... STA now stores one spelling and
  treats both (and differences in capitals) as the same project. Lists from
  earlier builds are cleaned up when STA starts.
- The home screen fits a narrower window (about 790 pixels instead of 1220):
  the photo and the text shrink when there is no room.

## 39. A narrower thumbnail panel (new in 1.0.31)

- **Changed:** the thumbnail panel can be made as narrow as its widest
  thumbnail. Its smallest width used to be the thumbnail size setting (the
  largest box a thumbnail may fill), but portrait pages fill only part of
  that box, so the panel kept a strip of empty space. On the TRS project the
  panel now goes down to about 194 pixels instead of about 300, which leaves
  more room for the page.
- Why the resize pointer seemed to do nothing: the edge between the page and
  the thumbnail panel can always be dragged, but the panel was already at its
  smallest width, so it could only get wider. It now gets narrower too.
- The thumbnails still fit completely: the width allows for the scroll bar
  as STA draws it (its style draws a wider bar than the standard size).

## 40. Thumbnails centered in their panel (new in 1.0.32)

- **Fixed:** the thumbnails had dark space on the left but none on the right,
  where the scroll bar covered their margin. STA centered them in a list it
  thought was wider than it is: it allowed for the standard scroll bar width,
  but its style draws a wider bar. It now measures the real scroll bar, and
  the thumbnails sit in the middle at any panel width.

## 41. Even selection box around a thumbnail (new in 1.0.33)

- **Changed:** the box around a selected thumbnail now has as much room above
  the thumbnail as beside it: 10 pixels instead of 5 at the top. The room
  below, with the page name, is unchanged. Each thumbnail takes 5 pixels more
  height in the list.

## 42. No scroll bar flashing while resizing the thumbnail panel (new in 1.0.34)

- **Fixed:** while you dragged the edge of the thumbnail panel, a horizontal
  scroll bar kept appearing and disappearing under the thumbnails (since
  1.0.32). The list shrank a moment before the thumbnails were centered
  again. The thumbnails always fit the panel's width, so the list no longer
  has a horizontal scroll bar, and the thumbnails are re-centered 30 ms after
  a resize instead of 150 ms, so they follow the edge more closely.

## 43. Side panel widths are remembered (new in 1.0.35)

- **Changed:** STA remembers how wide you made the thumbnail panel and the
  filter panel, and restores them the next time a project opens (also after
  quitting and starting STA again). It used to remember only the window.
- A narrow thumbnail panel is restored once the thumbnails have loaded (its
  smallest width depends on them), so for a moment after opening a project it
  can be wider, then it settles at your width. STA stops adjusting it after a
  few seconds, so it never undoes a width you set by hand.
- Stored in STA's settings file as mainWindow/filtersPanelWidth and
  mainWindow/thumbnailsPanelWidth.

## 44. Project info window (new in 1.0.36)

- **New:** File > Project info… (Ctrl+I) opens a window with everything about
  the open project. It can stay open while you work.
  - **Project:** the project file, when the project was begun, when it was
    last saved, and whether there are unsaved changes.
  - **Source scans:** the folder, the number of scans and their file types,
    their total size, the pages in the project, and the scan resolution.
  - **Output:** the folder, how many pages are up to date (the same test the
    batch run uses to skip pages), page size and output DPI, and the space
    used by finished pages, the editing cache and the thumbnails, plus free
    space on the drive.
  - **Progress:** a bar per stage with the pages it has processed.
  - **Settings overview:** output modes, background replacement and its
    images, pages with fill zones and the presets, and the pages that set the
    page size.
- **Paths:** move the mouse over a path and two buttons appear: copy the path
  to the clipboard (a short "Copied" confirms it) and show it in Explorer (the
  project file is selected in its folder).
- **Live:** progress, output, settings and unsaved changes update while you
  work. Folder sizes are measured when the window opens, after a batch run,
  and when you click Refresh.
- **Warnings** at the top, only when something needs attention: missing scans
  (with Relink…), mixed scan resolution, a missing background image, less
  than 2 GB free on the output drive.
- **Clear cache…** deletes the editing cache (fill zones, paper and tone
  bases) after asking. STA rebuilds these files when it needs them; the first
  visit to a page in Fill Zones then takes longer again. Thumbnails, scans,
  finished pages and the project are not touched.
- **Copy all** copies the information as text.
- How "processed" is counted: a stage counts a page that has its settings.
  If you change an earlier stage afterwards, the thumbnail shows a question
  mark again before this count drops.

## 45. Comic book file: CBR or CBZ with covers (new in 1.0.37)

- **New:** Tools > Create comic book file… packs the finished pages, with up
  to four covers, into one comic book file. It is a separate tool, not a
  stage: the covers take no part in the stages or the page size.
- **Covers:** four slots, Front (fc), Inner front (ifc), Inner back (ibc) and
  Back (bc), around the pages.
  - Drop one file on a slot and it goes into that slot.
  - Drop several files at once (on the row, or with Add covers…) and STA
    sorts them by the words in their names: fc or front, ifc or inside/inner
    front, ibc or inside/inner back, bc or back. Files without such a word
    fill the free slots in name order: one file is the front cover, two are
    the front and back cover, three skip the inner back cover. A note shows
    where each file went, with Undo.
  - Drag a cover onto an empty slot to move it, or onto another cover to swap
    the two. Right-click a cover for Choose… and Remove. Empty slots are left
    out of the file.
  - JPG covers are copied as they are, byte for byte. PSD and TIFF covers are
    converted to JPG.
- **File names inside the comic:** a pattern, by default
  "{project} {n}{cover}", numbered from 001 in reading order through the
  covers: "Name 001 fc.jpg", "Name 002 ifc.jpg", the first page
  "Name 003.jpg", and so on. The cover labels and the number of digits can be
  changed; a preview shows the first and last names.
- **JPG conversion** uses STA's own JPEG library (libjpeg-turbo 3.2.0).
  - Named profiles, shared by all projects. "Reading copy" matches common
    IrfanView settings: quality 80, chroma subsampling on, not progressive.
    "Archive" is quality 92 without chroma subsampling. Save… stores the
    current settings as a new profile or updates the chosen one.
  - More options: limit the height, no chroma subsampling, grayscale pages as
    grayscale JPG (on by default, also for black-and-white pages), progressive,
    keep the resolution (DPI).
  - Convert to JPG only makes the JPG files in a folder next to the comic book
    file, without packing them.
- **Comic book file:**
  - CBR is a RAR 4 file, stored (no compression; JPG files do not compress
    further). STA writes it itself: WinRAR is not needed, and newer WinRAR
    versions no longer write RAR 4.
  - CBZ is a ZIP file, stored.
  - Save as: by default next to the project file, named after it.
  - Keep the JPG files keeps them in a folder next to the comic book file.
  - Add ComicInfo.xml (off by default): a small file with series, volume,
    number, year and publisher that comic library programs read, filled in
    from the project name when you turn it on ("Frontier Stories v17 n02
    [1948-Spring]" gives series Frontier Stories, volume 17, number 2, year
    1948). It also marks the cover pages.
- **Before it runs:** a warning shows pages without a finished file, or pages
  that are not up to date (the same test the batch run uses), with Process
  pages. Two files with the same name, a missing cover, and replacing an
  existing file are asked about or stopped.
- **While it runs:** a progress page with four steps and Cancel. Cancel leaves
  no half-written file. The finished page shows where the file is, what is in
  it, its size and the time it took, with Copy path and Show in Explorer.
- Pages are converted in parallel. The finished pages are read straight from
  the output folder; nothing in the project, the scans or the finished pages
  is changed.

## 46. Comic JPG files match IrfanView's (new in 1.0.38)

- **Smaller JPG files, the same pictures.** STA now fits the JPG coding tables
  to each picture, as IrfanView does. The pictures do not change at all; only
  the files get smaller: 2-4% for pages and 12% for the Big-Book v15 cover in
  the comparison, about a third on the plain synthetic test pages.
- **Compared with IrfanView 4.76** at your IrfanView settings (quality 80,
  chroma subsampling on, not progressive): on 15 files (TRS and Big-Book v15
  pages, the Big-Book v15 cover at 600 dpi, a grayscale and a black-and-white
  page) STA's JPG files are now the same as IrfanView's, byte for byte.
  Before this build the pictures were already identical, but STA's files were
  4.5% larger.
- **No made-up resolution.** A cover without a stored resolution (a PSD or
  TIFF that does not state its DPI) used to get 96 dpi in its JPG, a default
  that was not the scan's. It now gets no resolution, like IrfanView. Covers
  and pages that state their DPI keep it, as before.
- One difference remains, in IrfanView: for STA's black-and-white TIFF pages,
  IrfanView (with "Keep EXIF" on) adds a 2 KB "Exif" block that holds no EXIF,
  only bytes copied from the start of the TIFF. STA writes no such block.

## 47. Comic book window: cover preview, file name and folder; Show in Explorer fixed (new in 1.0.39)

- **Hold the mouse button on a cover** to see it large, in a window over
  everything that fits the screen; let go and it closes. The picture is shown
  at its own size or smaller, never enlarged.
- **Double-click a cover** to open it in the program Windows uses for that
  file type (Photoshop for a PSD, for example). Double-clicking an empty slot
  still lets you choose a file. The right-click menu has Open too.
- **File name and folder are separate fields.** The file name has ".cbr" or
  ".cbz" next to it; the folder has Browse… to pick another folder. A long
  folder is shown shortened in the middle while you are not editing it, so the
  drive and the last folders stay readable; the full path is in its tooltip
  and appears when you click into the field. Next to the project and named
  after it is still the default, and still follows a renamed project.
- **The window cannot be made smaller than its content.** No more cut-off
  parts or a horizontal scroll bar; the window grows when More options or the
  ComicInfo fields open. Only on a screen too short for it does the window
  scroll up and down.
- "No chroma subsampling" is shorter; its explanation is in the tooltip.
- Cover thumbnails are sharp on scaled displays (125%, 150%).
- **Fixed: Show in Explorer opened Documents.** In File > Project info (the
  folder button next to the project file) and on the comic book window's
  finished page, a path with spaces, such as "D:\Scans\_IN PROGRESS\...",
  made Explorer open Documents instead of the folder. Explorer now gets the
  path the way it expects, and the file is selected in its folder.

## 48. Teal accents and rounded controls (new in 1.0.40)

The look from the mockup (https://claude.ai/artifact/U5ch5roc5fFEuzPhZYTp1u),
in the dark and the light scheme. Only colors and corners change: grays,
fonts, sizes, spacing, icons and the page view stay as they were.

- **Teal instead of blue** for the border of a button, field or list under
  the mouse or with keyboard focus, and for selected toggle buttons.
- **Checked boxes and option buttons are teal**, with a dark tick in the dark
  scheme and a white one in the light scheme (they were light gray or dark
  gray).
- **The selected stage** has a teal bar and a teal number, its row a teal tint,
  and the Go button is a teal pill with a play triangle.
- **Panel section titles are teal**, with a chevron (down when open, right
  when closed) instead of the boxed - and +. In the Output panel a click on a
  title also opens or closes its section. A section that is not available in
  the chosen mode has a gray title and chevron.
- **The selected thumbnail** has a rounded teal outline on a tinted
  background (it was a gray box); other selected thumbnails a thin one.
- **The selected Output tab** beside the page has a teal edge.
- **Rounded corners:** 4 px on buttons, fields, drop-down lists, tooltips,
  group boxes and scroll bar handles. The home screen keeps its larger
  buttons and its own teal.
- Selections in menus and lists, text selection and progress bars use the
  same teal.
- The comic book and Project info windows use the same teal shades as the
  rest. In the dark scheme the text teal is a little lighter than before, so
  it reads well on the gray (4.8:1).
- **Fixed: "Apply to…" cut off.** At the side panel width STA starts with,
  the "Apply to…" buttons in the Output panel were cut off. The panel now
  cannot be made narrower than its content.

## 49. Comic book names from patterns; defaults for new projects (new in 1.0.41)

Mockup: https://claude.ai/artifact/6bgAKjuKvVFqRFmdYC6yKb (the bottom board).

- **Issue details** (Series, Volume, Number, Year, Month, Publisher) are
  always shown. The first time, STA fills them in from the project name
  ("Big-Book Western v15 n04[1945-08]" gives Big-Book Western, 15, 4, 1945,
  08). They are used for the names, and for ComicInfo.xml when that is ticked
  (ComicInfo.xml now also has the month).
- **The comic book file's name is a pattern** too, with the same codes as the
  files inside: {project} {series} {volume} {number} {year} {month}
  {publisher}; inside the comic also {n} and {cover}. A number after a colon
  pads with zeros: {number:2} gives 04. Example:
  "{series} v{volume} n{number:2} [{year}-{month}]" gives
  "Big-Book Western v15 n04 [1945-08].cbr". The folder is still its own field.
- **Codes ▾** beside each pattern lists every code with its value for this
  project; a click adds the code where the cursor is. **Reset** puts your
  default pattern back.
- **A code without a value** is left out together with the letters in front
  of it: with no volume, "v{volume}" disappears. Brackets left empty go too.
  Such a code, and a code STA does not know (a typing error), is named in a
  line under the preview.
- **Defaults ▾** (top right): Save as default for new projects keeps both
  patterns, the labels and digits, CBR or CBZ, the JPG settings, Keep the JPG
  files, ComicInfo.xml and the publisher in STA's settings. A project that
  never used the window starts with them; a project keeps its own copy once
  you change something, so changing the default later does not rename
  anything in projects you already set up. Reset to my defaults and STA's
  original settings bring a project back to either; covers, folder and issue
  details stay the project's.
- Opening the window no longer counts as a change to the project: defaults
  and issue details are only shown until you change something.
- **Fixed: the cover preview cut large covers off.** Holding the mouse button
  on a large cover showed it in a window of at most two thirds of the screen;
  the whole cover now shows, up to 90% of the screen.

## 50. Comic book window tweaks; readable hints in empty fields (new in 1.0.42)

- **Folder above Name**, so the name pattern sits right above the file name
  it gives.
- **Padding with more digits:** any number after the colon works, for
  example {volume:3} gives 007 for magazines with more than 99 volumes. The
  Codes menu now says so.
- **"Write the DPI into the JPG files"** (was "Keep the resolution (DPI)")
  only stores each picture's resolution in the JPG file; the pixels are never
  changed by it. A 600 dpi PSD cover stays 600 dpi whether it is ticked or
  not. To make pictures smaller, use Limit the height.
- **Edit** in a cover's right-click menu opens it in the image editor set in
  Settings > Miscellaneous (or the program Windows uses for it, when none is
  set). Open and double-click still use the Windows program.
- **Fixed: hints in empty fields were black on dark gray** in the dark scheme
  (for example "Use the system default ..." in Settings > Miscellaneous). They
  are now light gray; in the light scheme a darker gray.

## 51. Covers at the project's DPI; spaces in the file names inside (new in 1.0.43)

- **Convert to the project's DPI** (JPG conversion, More options): a cover or
  page with a higher DPI than the project's output is scaled down to it, for
  example a 600 dpi front cover to 300 dpi (half as wide and high), and its
  JPG says 300 dpi. The project's DPI is the output DPI most pages use; the
  option shows it, for example "(300 dpi)". A JPG cover above that DPI is then
  converted instead of copied as is. Off by default; kept in JPG profiles,
  defaults and the project.
- **Spaces** (where the cover labels were): Keep, Remove, Use _ or Use - in
  the names of the files inside the comic, for example
  Big_Book_Western_1945-08_p003.jpg. Doubled separators become one. The comic
  book file's own name keeps its spaces.
- **Cover labels** (fc, ifc, ibc, bc) are now changed in each cover's
  right-click menu: Label in file names….

## 52. Ctrl+B opens the comic book window (new in 1.0.44)

- **Ctrl+B** opens Tools > Create comic book file… (B for book). The Tools
  menu shows the shortcut next to the item.

## 53. Fixed: Show in Explorer in the comic book window (new in 1.0.45)

- **Show in Explorer** on the comic book window's finished page opened
  Documents when the path had spaces (for example D:\Scans\_IN PROGRESS\…).
  It now selects the comic book file in its folder, using the same fix as
  Project info. Correction: the 1.0.39 notes said this button was fixed too;
  it was not, until this build.

## 54. Fixed: inserted pages keep their order (new in 1.0.46)

- Inserting two or more files **before** a page put them in reverse
  order (page-002 ahead of page-001). They now go in in name order,
  before or after the page. Several images in one multi-page TIFF
  inserted after a page also keep their order now.

## 55. Removed: OpenGL acceleration (new in 1.0.47)

- The setting **Accelerate user interface with OpenGL** (Settings,
  General) is gone. It only changed how the page view is put on screen,
  and was measurably slower: page turns took twice as long (97 against
  49 ms) and redraws more than four times as long. The page scaling it
  might have sped up is done on the CPU either way.
- The page view now always uses the normal drawing surface, as it
  already did for everyone with the option off (the default). An old
  enable_opengl entry in the settings file is ignored.
- Qt6OpenGL.dll and Qt6OpenGLWidgets.dll are no longer shipped.

## 56. Import PDF (new in 1.0.48)

- **File > Import PDF…**, or **Import PDF…** on the home screen, turns the
  pages of a PDF into TIFF files (page-001.tif, page-002.tif, …) and then
  opens New project with them already added. From there everything works as
  with a folder of scans.
- The window shows the number of pages and the page size, and finds the
  resolution of the scans inside (for example 300 DPI). Keep that resolution
  and the scans come back pixel for pixel: tested on JPEG scans and on
  lossless color, gray and black-and-white images.
- **Color: Automatic** keeps color pages in color, saves gray pages as
  8-bit grayscale and pure black and white pages as 1-bit TIFF. Color and
  Grayscale force one kind for all pages.
- The pages go into a new folder next to the PDF, named after it. STA never
  overwrites: if page files already exist there it asks for another folder.
  The PDF itself is only read. Cancel removes the pages written so far.
- A PDF made from text (no scans inside) is drawn at the resolution you pick.
  Password-protected PDFs are refused with a message.
- Uses Qt PDF (Qt6Pdf.dll and Qt6Network.dll, added to the package).

## 57. Level presets (experimental, new in 1.0.49)

- Turn on in **Settings > Miscellaneous > Experimental features > Level
  presets**. The Output stage then has a **Level Presets** panel for
  Color/Grayscale and Mixed pages.
- It recreates a Photoshop lightening routine without Photoshop:
  - **Lighten paper** 20-70: the Levels white slider moved in by that much.
  - **Auto contrast**: the darkest ink stretched to black, measured on each
    page like Photoshop's Auto Contrast.
  - **Midtones** 25/50/75: the Levels middle slider moved left by that much.
- Checked against three before/after pages made in Photoshop (Lighten 40,
  60 and 70 with Midtones 75): on average less than half a brightness level
  apart (out of 255), 98% of pixels within 3 levels.
- Blank pages, where Auto Contrast has nothing to measure, get the black
  point of a typical text page instead of a dark, stretched paper texture.
- Use **Apply to…** for more pages. Black and white output is not affected.
  Turning the setting off hides the panel; pages that use level presets keep
  them.
- Midtones 25 and 50 are calculated from the slider position; only 75 has
  been compared with Photoshop so far.

## 58. Level presets: Darken ink (new in 1.0.50)

- New setting at the bottom of the Level Presets panel: **Darken ink**
  Off/25/50/75/100. It is applied after the other level steps and pulls dark
  ink towards black, so text and line art get more contrast against the
  paper.
- Paper and light tones (brightness 192 and up) keep exactly their color;
  the ink keeps its hue and only gets darker. Pure black stays black.
- On the Argosy test pages the darkest ink goes from brightness 82 to about
  68 (50), 61 (75) and 55 (100); recent hand-made pages measured 51-68.

## 59. Content box: binding holes (new in 1.0.51)

- Select Content's automatic content box no longer stretches out to binding
  holes (staple or sewing holes) in the side margin. Before, the box often
  ran 150-250 pixels past the text to take them in.
- Cause: a hole mark is a dark blob about the size of a letter, on a text
  row, so the detector counted it as a line of text and kept it. For the
  left and right edges, text now has to be a line at least twice as wide as
  it is tall.
- Tested on a 79-page Rangeland Romances scan corrected by hand: the 12
  pages with holes in the box now end at the text (within 2-13 pixels of the
  hand-set box); no page got worse. On the 126 TRS pages only two boxes
  change: page 127 loses a few pixels of empty paper on the left, page 50
  moves 2 pixels.
- Only affects pages where the content box is detected again (Auto). Boxes
  already stored in a project stay as they are.

## 60. Content box: dots below the text (new in 1.0.52)

- A lone dot or small stain well below (or above) the text no longer pulls
  the content box down to it. Before, such a mark could count as a short
  line of text and was kept.
- A short line at the top or bottom now counts as text only when it holds
  a letter-like mark: upright and about letter height. Page numbers keep
  counting as text and stay in the box; round dots and squat blots do not.
- Tested on the Argosy 1939 and Rangeland Romances sets corrected by hand:
  Argosy page 100 now ends at the text (was 278 pixels too low); no other
  page changed, page numbers included. On TRS three boxes move 2 pixels.
- Not covered: stains right under the last line (Argosy pages 52 and 53).
  They sit too close to the print to cut safely.

## 61. Content box: faint marks in the side margins (new in 1.0.53)

- Faint scratches, smudges and specks just left or right of the text no
  longer widen the automatic content box.
- A side moves in only when everything beyond the text column is faint
  (well lighter than the print) and sparse. Page numbers, drop caps and
  other letter-shaped print stay in, and any darker piece out there (a
  hyphen, a quote, a picture) leaves that side as it was.
- Tested against hand-corrected boxes: on Big Book Western pages 16, 19,
  20 and 47 the box now ends at the text (19: 34 -> 4 px, 20: 24 -> 4 px);
  no page got worse. On TRS seven boxes lose a faint mark (checked by eye:
  scratches and smudges only).
- Not covered: darker marks such as punched holes, pencil lines or a
  speck as dark as print; those still need a manual correction.

## 62. Select Content: Trim panel (new in 1.0.54)

- A new **Trim** section in Select Content, between the Page Box / Content
  Box group and Page Size Calculation. It starts collapsed; once opened or
  closed, it stays that way.
- Top, Bottom, Left and Right trim the content box on that side, in
  millimeters with a 0.1 step. Negative values make the box larger. The box
  always stays inside the page.
- As in the Margins panel, Top/Bottom and Left/Right are linked by a chain.
  Click a chain to break it and set the two sides separately.
- Changing a field trims the current page at once. **Apply to…** sets the
  same trim on other pages (all pages, selected pages, every other page,
  and so on).
- A trim is measured from the page's untrimmed box. Applying the same trim
  twice does not trim twice, and a trim of 0 brings the original box back.
- An Auto box keeps its trim when it is detected again, for example after
  Auto deskew.
- Drawing or resizing the box by hand, the [ and ] keys, and Disable all
  end the trim on that page.
- Pages whose content box is disabled or not detected yet are skipped, and
  a message says how many.
- Projects: a trimmed page saves its trim and its untrimmed box. Pages
  without a trim are saved exactly as before.

## 63. Ctrl+A selects the shown thumbnails (new in 1.0.55)

- **Ctrl+A** selects every thumbnail in the list, in every stage.
- In a filtered view (for example Filter: Excluded from size calculation)
  only the pages the filter shows are selected, not the whole project.
- The current page stays the same. "Selected pages" in the Apply to…
  dialogs then means exactly these pages.
- While you type in a text or number field, Ctrl+A still selects the text
  in that field.

## 64. Tidier panels (new in 1.0.56)

- A collapsible section's **Apply to…** button now shows only while the
  section is open. A closed section shows just its title, and its header
  keeps the same height, so nothing below it moves. This applies to every
  section in Select Content and Output.
- The Trim panel (Select Content) now looks exactly like Margins (Page
  Layout): the same chain buttons (no button frame, the same icon size,
  a highlight only on hover) and the same fields.
- The number fields in Trim and Margins are narrower, sized for values
  like 10,0 mm (or 1,25 in, 120,0 px).
- Closed sections no longer leave empty space. Before, a section you had
  just closed (for example Processing or Output Resolution in Output)
  could keep its open height as a blank area, and a long title such as
  "Output Resolution (DPI)" made its header taller than the others. Closed
  headers are now all the same height, and spare room stays at the bottom
  of the panel.

## 65. Comic book: several covers dropped on a slot (new in 1.0.57)

- Several cover files dropped on a slot now fill **that slot and the empty
  slots after it**, in reading order (front, inner front, inner back,
  back) and in name order. Two files dropped on the front cover become
  the front and inner front cover; before, the second one went to the
  back cover.
- Slots that already hold a cover are skipped. When the files run past
  the back cover, earlier empty slots are used.
- Files whose names say where they belong (fc, front, inside back, bc and
  so on) still go to that slot.
- Files dropped **between** the slots are placed as before: one is the
  front cover, two are front and back, three leave out the inner back.
- One file dropped on a slot still replaces that slot's cover.

## 66. Preview mode (new in 1.0.58)

- **Tools > Preview (Ctrl+P)** shows the rendered pages one at a time, full
  screen on a black background, like a comic book reader. It starts at the
  active thumbnail.
- **Tools > Preview from the start (Ctrl+Shift+P)** starts at the first
  page. Covers added in the comic book exporter are shown too: the front
  and inner front cover before the pages, the inner back and back cover
  after them.
- **Page Down / Page Up** or the **mouse wheel** turn the pages (the arrow
  keys and Space work too). **Home** goes to the first page, **End** to the
  last.
- **G** or **Ctrl+G** opens Go To Page.
- **[** and **]** make the page lighter or darker. It works on grayscale
  pages with Convert paper to grayscale on, like these keys in Output. The
  page is rendered again in the background and the new version appears
  when it is ready. Nothing else can be edited here.
- **Esc** closes the preview, and STA shows the page you saw last (for a
  cover, the nearest page).
- Preview shows the files in the output folder. A page that has not been
  rendered yet shows a short note instead.

## 67. Comic book: Process pages in the background (new in 1.0.59)

- **Process pages** in the comic book window no longer closes the window
  and starts the batch. It processes only the pages that are not up to
  date, one by one in the background, and the window stays open.
- The yellow bar shows the progress ("12 of 30 done"), and the button
  becomes **Stop** (it stops after the page being processed).
- Create CBR/CBZ and Convert to JPG only are off while pages are being
  processed. When all pages are done, the warning goes away and you can go
  on.
- You can close the window while it works; the pages are still processed.

## 68. One panel style in all six stages (new in 1.0.60)

- Every panel in the left column now has the look of the Output panels:
  a teal title with its chevron, a line above it, and the panel's own
  **Apply to…** on the right, shown only while the panel is open.
- Fix Orientation: Rotate (with the stage's Apply to…) and Trim scan.
- Split Pages: Page Layout (Change… stays inside it) and Split Line.
- Deskew: Deskew, with its Apply to… in the title row.
- Select Content: Page Box and Content Box are no longer inside a shared
  frame. Each has its own Apply to…, which applies only that box.
- Page Layout: Margins (Fix DPI… stays inside it), Alignment and Guides
  Help.
- **Trim scan** (Fix Orientation) starts closed every time you open or
  start a project.
- Fixed: a closed section sometimes needed two clicks to open (seen with
  Trim in Select Content). Its saved open/closed state was restored by the
  first click and closed it again; it is now restored when the panel is
  built, so one click always opens or closes a section.

## 69. Trim follows your typing; DPI and Fix DPI on one row (new in 1.0.61)

- **Trim (Select Content):** the content box on the page now moves while
  you change Top, Bottom, Left or Right, without reloading the page. The
  Page Box and Content Box buttons no longer flash.
- Before, every change reloaded the page, and changes made while it
  reloaded were lost: typing 16 could end as 1 mm. Changes are now
  collected for a quarter of a second and applied together, so typing 16
  gives 16 mm.
- The arrows of the Trim fields now step 1 mm, like Margins. The old
  0.1 mm step moved the box by about one scan pixel, too little to see.
  You can still type values like 0,5.
- **Margins (Page Layout):** the Source DPI dropdown is labeled **DPI**
  and sits on one centered row with Fix DPI…; the empty row below it is
  gone. The Custom fields are centered under it.
- Labels in the panels no longer end with a colon (Angle, Auto rotation
  (all pages), Top/Bottom/Left/Right in Trim scan, Color, Method, Reduce
  noise, Level, Sensitivity (%), Horizontal mode, Vertical mode and the
  Threshold settings), as most labels already were.

## 70. Deskew panel: one centered block (new in 1.0.62)

- View, Rotation, Angle, Oblique and Angle are one centered block. All
  labels are right-aligned (View was left-aligned before).
- Grid, Frame, Auto and Manual all have the same width, and the two Angle
  fields are as wide as one button, so both columns line up.
- "Auto rotation (all pages)" and "Measure from top page edge" are
  centered under the block.

## 71. Deskew panel: compact and evenly aligned (new in 1.0.63)

- The two Angle labels now end at the same right edge as View, Rotation
  and Oblique (they were indented).
- The buttons and angle fields are 20 px narrower (10 px on each side of
  the widest button, Manual).
- The angle values are centered, like the button texts.

## 72. Select Content panel: compact buttons (new in 1.0.64)

- Page Box and Content Box: Auto, Manual and Disable are on one centered
  row, in that order, with the same compact width as the Deskew stage.
- Deskew section: Auto deskew and Auto oblique share a centered row, with
  Reset centered below them. The three are one width, just wide enough for
  the longest label.

## 73. Consistent wording and controls that explain themselves (new in 1.0.65)

From the UI audit (UI-008, UI-023, UI-024, UI-026, UI-029, UI-031 and the
cross-application rules):

- Sentence case for all labels, titles, menus and tooltips ("Save project",
  "Page box", "Paper cleanup"). Stage names keep their capitals (Fix
  Orientation, Split Pages, Deskew, Select Content, Margins, Output).
- One name per concept: "stage" (the dock is now called Stages; the stage
  shortcuts say "Switch to the Deskew stage" instead of "Switch filter to
  orientation"), "black and white", ScanTailor, "Relink files…", US
  spelling (color, gray, millimeters).
- "…" everywhere, never "...", and "×" in dimensions ("300 × 300",
  "167 × 239 mm").
- Grayed-out controls say why in their tooltip, e.g. "Used when Rotation is
  Manual.", "Turn on Enable manual trim first.", "Available in color mode,
  with Fill offcut turned on." This covers the Fix DPI dialog, Trim scan,
  Dewarping, background images, Settings and Default parameters.
- Every icon-only button has a tooltip and a name for screen readers
  (toolbar, page navigation, rotate, split layout, alignment, link chains,
  section arrows).
- Status bar: "Page 2 of 126" instead of "p. 2 / 126"; the file name has the
  tooltip "Source file: <path>"; "Fill zones: 126 ready, 2 skipped" instead
  of "Fill cache", with a tooltip that explains "skipped".
- Fix DPI: tabs "Needs fixing" and "All pages"; an empty Needs fixing tab
  says "All pages have a usable DPI."
- Settings: thumbnail "Image quality" and "Display size" show "px" and
  explain what they change.

## 74. Long tooltips wrap into short lines (new in 1.0.66)

- A long tooltip no longer runs across the screen on one line. Every
  tooltip with a line longer than 70 characters is shown broken into lines
  of about 60 characters, at word boundaries. This works everywhere in the
  app, also for tab tooltips; the texts themselves are unchanged.

## 75. Output tabs on top; Deskew values in Select Content; Default parameters tidied (new in 1.0.67)

From the UI audit (UI-018, UI-022, UI-028, UI-002):

- **Output:** 1.0.67 moved the Output view tabs to a tab bar above the
  image; 1.0.68 puts them back on the right edge (see section 76).
- **Select Content, Deskew section:** shows the page's current values, e.g.
  "Rotation 0,44° (Auto) · Oblique 0,00° (Manual)", with an "Edit in Deskew"
  link (N or Ctrl+3) that opens the Deskew stage. The buttons are unchanged.
- **Default parameters:** each tab's settings start at the top left instead
  of floating in the middle. The profile list has a "Profile:" label, and
  Units is a list next to it: choosing other units converts the page size
  and margins (pixels use the profile's output resolution).
- **Side panel width:** checked in all six stages at the narrowest width
  the panel allows; nothing is cut off any more (the panel never gets
  narrower than its contents).
- Small text fixes: "Auto margins", "Equalize illumination (black and
  white)", "Black and white foreground", "…" in the Deskew Apply to menu.

## 76. Output tabs back on the right edge (new in 1.0.68)

- The Output, Picture zones, Fill zones, Dewarping and Despeckling tabs are
  back as vertical tabs on the right edge of the image, as before 1.0.67.
  A tab bar above the image took vertical space and drew attention to
  rarely used tabs. Alt+1 to Alt+5 switch them as before.

## 77. Fixed: Ctrl+click on a speck next to a fill zone (new in 1.0.69)

- Ctrl+click on a small speck close to the edge of another fill zone, for
  example just inside the text block of a "fill outside rectangle" preset,
  was refused with "This mark is already inside a fill zone". The new spot
  zone only touched the edge of the other zone. Now a speck is refused only
  when it really lies inside a fill zone; a spot zone may overlap the edge
  of its neighbor.

## 78. Shift steps ten times faster in number fields (new in 1.0.70)

- Hold Shift while you click a number field's arrow, turn the mouse wheel
  over it or press Up/Down, and the value moves ten steps at once. Paper
  tolerance goes 20, 30, 40; the Deskew rotation angle 0.1° and the oblique
  angle 1° at a time; Trim and Margins 10 mm. This works in every number
  field, also in dialogs. (Before, Ctrl did this, but not everywhere.)
- Paper tolerance is now a whole number, on the Output panel and in Default
  parameters. A page saved with a decimal value shows it rounded; it keeps
  the saved value until you change one of that page's paper settings.

## 79. Languages work, eight of them up to date (new in 1.0.71)

- The language files were never found: STA looked for scantailor_*.qm
  while the files are named scantailor-advanced_*.qm, so STA always ran in
  English and the Language list in Settings was grayed out. Fixed.
- **Settings > General > Language** now lists English, Deutsch, Español,
  Français, Italiano, 日本語, 한국어, Polski, Português and Русский, each in its
  own language. After a change STA asks you to restart, so every panel shows
  the new language.
- German, Spanish, French, Korean, Polish and Russian are brought up to date
  with this version: every text of STA is translated, including everything
  added since ScanTailor Advanced. Italian and Japanese are new and complete.
  Portuguese is unchanged and shows newer texts in English.
- Without a choice in Settings, STA follows the Windows language: a German
  Windows (de-DE, de-AT, de-CH) now starts in German.
- The new translations were made by machine and checked for placeholders,
  markup and line breaks; corrections by native speakers are welcome.

## 80. Translated panels as narrow as in English (new in 1.0.72)

- In Russian the side panel became more than twice as wide as in English
  (537 instead of 327 px in Select Content), and German, Italian and Polish
  were 50-80 px wider: long button labels such as "Автоматическая
  компенсация наклона" set the width of the whole panel.
- Short labels on the compact buttons in all eight languages (for example
  Russian "Авто поворот" / "Авто скос", German "Auto begradigen" / "Auto
  Schräglage"); the tooltips still explain them in full. The Russian
  "Lock aggregate size for matching" box is shorter too.
- The "Edit in Deskew" link in Select Content wraps when it is long.
- If a row of equal buttons would still be too wide for the panel, its buttons
  now stand one above the other instead of widening the panel.
- Every stage panel is now at most 40 px wider than in English in every
  language (most are the same width).

## 81. The side panel keeps one width in all six stages (new in 1.0.73)

- The panel with the stage options changed width when you went from stage to
  stage (each stage made it just wide enough for itself). Its narrowest width
  is now that of the widest stage, measured when a project opens, so it no
  longer jumps when you switch stages. You can still make it wider.
- A panel that needs more room once a page is shown in it (Output) can widen
  it the first time; STA remembers that width (per language), so from then on
  it stays the same.
- Shorter texts where a translation made the panel wider than in English:
  for example French "Verrouiller la taille globale", Italian "Affina angoli
  della pagina", Spanish "Medir desde el borde superior", Russian "Измерять
  от верхнего края".

## 82. Excluded pages can be moved past the page edge (new in 1.0.74)

- In Margins, the content of a page that is left out of the page size
  calculation can now be dragged (or moved with the arrow keys, or snapped to
  a guide) past the edge of the page. The part that goes past the edge is cut
  off. Use it to put a heading on a guide when the content box also holds a
  torn edge or other paper above it.
- Before, the content stopped at a margin of 0: dragging further only made the
  opposite margin larger, and on a page taller than the common size that part
  was cut off anyway, so the output did not change.
- The margin field then shows a negative value (for example Top -8.0). At most
  a quarter of the content can go past each edge.
- Pages that set the common page size work as before: their margins stop at 0.

## 83. Reset in Margins: hold Alt (new in 1.0.75)

- Hold Alt in the Margins stage and the Apply to… buttons read Reset. A click
  puts that section of the current page back to Settings → Default
  parameters: Margins resets the four margins and Auto margins, Alignment
  resets the alignment and its modes. Whether the page counts for the page
  size is kept. Then the page is fitted to the window, like Ctrl+0.
- Release Alt and the buttons read Apply to… again. The tooltips and the
  Guides help mention it.
- Triple-click in the Top, Bottom, Left or Right field sets it to 0. A linked
  field goes to 0 too, as when you type the value.

## 84. Excluded pages: move the content anywhere on the page (new in 1.0.76)

- Only for pages left out of the page size calculation. In 1.0.74 their
  content could go past the page edge by at most a quarter of the content
  box, so a small content box could hardly move. That limit is gone: the
  content box can be moved anywhere on the page.
- A piece of the content always stays on the page (10 mm each way, or the
  whole box if it is smaller), so you can always grab it with the mouse and
  move it back.
- Pages that set the common page size work as before: their margins stop
  at 0.

## 85. End and Home stay on the last and first page in a sorted list (new in 1.0.77)

- In Select Content and Margins, with the thumbnails ordered by height or
  width, End sometimes jumped to a page in the middle of the list (and to
  the next one on every press). Pages that still had to be detected again
  (for example after Apply to… copied a content box to them) were put at the
  back of the list; visiting one detected it and moved it to its real place.
- Such pages now sort by their stored size like all other pages, and pages
  of equal size keep one fixed order.
- If the page that End (or Home) goes to still moves after it is detected
  again, STA goes on to the page that is now last (or first).

## 86. Ctrl-click removes the speck you click (new in 1.0.78)

- In Fill zones, Ctrl-click on a speck no longer guesses whether the mark
  might be a letter: you decided it is a speck. Before, a speck as tall as
  the nearby letters (or taller than 0.7 mm where STA could not make out
  separate letters) was refused.
- What is still checked is what the fill zone needs: a mark at or right next
  to the click, at most 5 mm (was 3 mm), with clean paper around it so the
  zone covers nothing else, and not already inside a fill zone.
- When a click is refused, the status bar now says why: no mark there, larger
  than 5 mm, too close to other ink, too close to the page edge, or paper too
  dark. Draw a fill zone by hand in those cases.

## 87. Faster Fill zones (new in 1.0.79)

- Going from page to page in Fill zones is now about as fast as in Output
  when the pages are already rendered. Before, each page waited 0.3-0.6 s
  while STA searched again for the paper sample of a preset's texture fill;
  that search now runs in the background after the page is shown.
- A rendered page stays on screen as it is until you change a zone; it is no
  longer rendered again behind the scenes on every visit.
- Stacked presets render faster: a fill zone that a later zone covers
  completely (a wider preset frame thrown over one that missed a bit) is
  skipped, because it does not show in the result. Three stacked frames took
  about 2 s per page, now about 1 s. The covered zones stay in the project,
  so each preset can still be removed on its own.

## 88. Preview shows fill zones you just added (new in 1.0.80)

- After an edit in Fill zones, STA saves the page's output once you pause
  for a moment. Opening Preview (Ctrl+P) before that showed the page as it
  was saved before the edit, for example still with the hole.
- Preview now renders every page whose fill zones changed after its output
  was saved, starting with the page it opens on, and shows it once it is
  done ("Rendering the changed fill zones…").

## 89. Drag and drop in the thumbnails (new in 1.0.81)

- Drag a thumbnail into the gap between two others to move that page there.
  Selected pages move together, in their order. A split scan moves as a
  whole (both halves).
- Drop image files (PNG, TIFF, JPEG, PSD) from Explorer into a gap between
  two thumbnails to insert them there, in name order. Files already in the
  project are left out.
- A drop is only possible in a gap: over a gap a line shows where the page
  goes and the cursor shows it can be dropped; over a thumbnail the cursor
  shows it can't. Near the top or bottom of the list it scrolls.
- Only with Sort order set to Natural order (in a sorted list the place has
  no meaning), and not during batch processing; the status bar says so.
- The new order is saved with the project. Page settings and output files
  stay with their page.

## 90. Comic book window: pages as covers, live page count (new in 1.0.82)

- Drag a thumbnail onto a cover slot of the Create comic book window: the
  page's scan file becomes that cover and the page is taken out of the
  project, so it is not in the comic twice. Handy when the front and inner
  front cover were scanned along with the pages. The page's output files
  stay on disk. A half of a split scan, a page of a multi-page file or a
  PNG scan can't become a cover; the window says why.
- The window may stay open while you work: its count of pages that are not
  up to date now follows your changes (a moment after each one).
- Why moved pages show as not up to date: with two backgrounds (Paper
  cleanup, Replace background) the backgrounds alternate by page position,
  left and right. Moving a page shifts the pages in between one place, so
  their background changes and they need rendering again. With one
  background a move changes nothing.

## 91. Relink files and New project dialogs (new in 1.0.83)

- Relink files says what to do: a line at the top counts the missing files
  and folders and explains how to relink them. Each row starts with Found,
  Missing or Checking…, and its icon has a green check or a red cross, so
  the status no longer depends on color alone.
- New buttons Relink folder… and Relink file… for the selected row. They do
  what clicking the folder or the file name in the path above the list did;
  a relinked folder takes every file from that folder along.
- New project: the progress bar at the bottom only shows while the files
  load. Before, an empty bar was always there and looked stuck.

## 92. Easier to hit the drop place between thumbnails (new in 1.0.84)

- When you drag a page or files in the thumbnails, the top and bottom quarter
  of each thumbnail (at least 24 px) now count as the gap in front of or
  after it. Only the middle half of a thumbnail refuses the drop. Before, only
  the few pixels between two thumbnails worked.
- The drop marker is a thicker bar with an arrow head at each end, pointing
  into the gap where the page will go.

## 93. Dragging pages: several covers at once, the top of the list, faster scrolling (new in 1.0.85)

- Several selected pages dragged onto a cover slot of the Create comic book
  window: the first goes onto that slot, the next ones onto the empty slots
  after it, in list order. A page without a free slot stays in the project;
  a note says so (it no longer blocks the window).
- In front of the first page: the top edge of the first thumbnail is a drop
  place too, so a page can be moved to the very start.
- Scrolling while dragging: the band at the top and bottom of the list is
  taller, and the list scrolls faster the deeper the pointer is in it and
  the longer it stays there, so a long list is crossed in a few seconds.

## 94. The Deskew panel no longer fills in visibly (new in 1.0.86)

- When you switched to Deskew or went to another page, the panel first
  showed "?" for the angle and disabled Auto/Manual buttons, and filled them
  in once the page was processed. A page that was processed before now shows
  its stored angles and modes at once; processing only confirms them. A page
  that was never processed still shows "?" until its angle is known.
- The other stages already showed their stored values at once.

## 95. Less repeated work: faster page visits and stage switches (new in 1.0.87)

- Auto deskew is measured once, as STA's other Auto settings. A page on Auto
  with an angle other than 0° was measured again every time it was opened in
  Select Content, Margins or Output, with the same result. It is now measured
  again only when the page itself changes, after you change "Measure from
  top page edge" (every Auto page, once), or for pages you give Auto with
  Apply to… (each measures its own angle once).
- The mask used by double-click "find content" in Select Content and Margins
  is made when you first double-click, not on every visit.
- Batch processing no longer makes the on-screen view image of each page.
- The thumbnail list builds each thumbnail once when it is refreshed (it built
  all of them twice).
- Unused code removed. Output pictures are unchanged.
- Measured on TRS: a page visit in Margins about 135 -> 60 ms, a stage switch
  about 85 -> 40 ms.

## 96. Fill zones warm-up removed (new in 1.0.88)

- Opening a project no longer starts background processes that prepare the
  Fill zones editing images of every page with fill zones ("Fill zones:
  preparing ..." in the status bar). On a large magazine this wrote about
  1.9 GB to the out/cache folder.
- It is no longer needed: Fill zones shows the saved output at once, and the
  editing image of a page is made when you open it (and for the pages next to
  it), as before. Measured on Love Story: a page switch in Fill zones takes
  about 20 ms with or without the warm-up; only the first page you open after
  starting takes about 0.1 s longer, once.
- Output pictures are unchanged.

## 97. Image cache keeps recent pages longer (new in 1.0.89)

- When STA loads a scan for processing, it no longer first puts the raw file
  in its image cache only to replace it a moment later. In a full cache that
  briefly pushed out a page you had just viewed, so going back had to read it
  from disk again. This matters most on computers with little memory; on a
  16 GB computer the difference is too small to measure.
- Output pictures are unchanged.

## 98. Project info window: lighter refreshes (new in 1.0.90)

- While the Project info window is open it refreshes after each processed
  page. Every refresh tested for unsaved changes by writing the whole project
  in memory, about 0.1 s on a 900-page magazine, on the main window.
- Once that test finds unsaved changes, later refreshes reuse the answer
  until the project is saved again (about 0.01 s). Opening the window and
  Refresh still run the full test, and so does closing the project.
- Output pictures are unchanged.

## 99. Side panel no longer flickers when you switch stages (new in 1.0.91)

- Select Content and Margins showed their controls gray from the moment you
  opened the stage until the page was processed, then black. They now look
  final at once; while the page is processed, clicks and typing on them are
  ignored. Only when processing takes longer than 0.4 s do they turn gray,
  so you can see the page is busy.
- Margins shows the page's DPI at once (it showed "Custom" first).
- Output pictures are unchanged.

## 100. Side panel: no jump on the first visit of a stage (new in 1.0.92)

- The first time you opened a stage after starting STA, its panel was drawn
  before its layout was finished, then jumped: the Margins rows moved up,
  the Select Content and Deskew buttons moved sideways. Each panel is now
  laid out completely before it is shown.
- Deskew: a page that was never measured shows "?" until its angle is
  measured, instead of 0.00 that then changed.
- Split Pages: a page whose layout was detected before shows that layout at
  once, instead of "?" and the split line section first.
- Output pictures are unchanged.

## 101. Comic day, White on black pages and keyboard use (new in 1.0.93)

- **Comic Book: Day.** A new Day field next to Month, and a {day} code for
  names. Day is filled in from project names like "[1936-10-03]". An empty
  {day} is left out together with the dash in front of it, without a note,
  so one pattern works for monthlies and weeklies:
  "{series} v{volume:2} n{number:2} [{year}-{month}-{day}]" gives
  "[1936-10]" for a monthly and "[1936-10-03]" for a weekly.
- **ComicInfo.xml** now writes Month and Day separately (Month 10, Day 3).
  A Month of "10-03" from earlier projects is read as month 10, day 3. A
  month or day that ComicInfo.xml cannot hold is named under the file name
  instead of being left out silently.
- **Output: "White on black (inverted page)"** replaces "Black on white
  mode". It is unchecked for normal pages and checked for pages with light
  content on a dark background. Only the label is turned around: projects
  store the same value, and open unchanged.
- **Filter: "White on black pages".** The thumbnail Filter list (Select
  Content, Margins, Output) has a "White on black pages" item with a count
  while the project has such pages, and none otherwise. Pages Output has not
  processed yet count when Deskew detected them as light on dark.
- **Keyboard focus:** buttons no longer show Windows' own focus rectangle
  inside STA's teal focus border (it looked like a smaller button inside,
  for example Browse in the Comic Book window).
- **Tab order** now follows what you see, row by row and left to right: in
  every stage panel (also after sections open, close or move), Default
  Parameters, Settings, the Comic Book window (Folder and Browse before the
  name pattern), the start screen (recent projects before New project) and
  the main window (stage list, then the options, then the thumbnails). Open
  sections no longer have an empty Tab stop, and "Fill zone operations" can
  be reached with Tab.
- Output pictures are unchanged.

## 102. Qt's own texts translated, Portuguese complete, menu dividers (new in 1.0.94)

- **Qt's standard texts follow your language.** Message box buttons (OK,
  Cancel, Yes, No), the Copy/Paste menu of text fields and other texts that
  come from Qt itself stayed English in every language. STA now loads Qt's
  translation for the language you chose. Qt has no European Portuguese, so
  STA's Portuguese uses Qt's Brazilian Portuguese for these few texts.
- The 22 Qt translation files for languages STA does not offer are no longer
  in the package (3.5 MB less).
- **Portuguese is complete:** about 1,100 texts that were still English are
  now translated (European Portuguese).
- **Menu dividers** are always one screen pixel high. At 125 % or 150 %
  display scaling one divider (under "Save project as…" in the File menu)
  was drawn two pixels high.
- Output pictures are unchanged.

## 103. Preview: Ctrl-click removes specks; Esc shows the right page at once (new in 1.0.95)

- **Ctrl-click a speck in Preview** (Ctrl+P) to remove it, as in Fill zones:
  STA adds a small fill zone over the mark, renders the page again and shows
  the result. In Color mode the patch gets paper texture from the page; in
  the other modes it is white, as in Fill zones.
- **Ctrl+Z** in Preview takes back the last speck removed on that page.
- A click on text or on a mark larger than 5 mm is refused, with the reason
  at the bottom of the screen.
- The mouse pointer shows when you move the mouse and hides again after
  1.5 seconds.
- A speck zone made in Preview is tied to the output page, as fill presets
  are. Opening the page in Fill zones turns it into an ordinary zone. If you
  change deskew or margins before that, the patch stays where it was on the
  output page.
- **Esc:** Preview stays on screen until the main window has loaded the page
  you were on, then closes. Before, the main window first showed the page
  Preview was started on, for a moment. If loading takes longer than 3
  seconds, Preview closes anyway.
- Output pictures are unchanged.

## 104. Preview is the Fill zones editor, full screen (new in 1.0.96)

- **Tools > Preview (Ctrl+P)** now shows the Fill zones editor full screen,
  without the menus, the status bar, the stage and option panels, the
  thumbnails, the Output tabs and the Fill zones bar. Everything works as in
  Fill zones: click for a polygon, Shift-drag for a rectangle, Ctrl+Shift-drag
  to fill outside a rectangle, Ctrl-click to remove a speck, the fill preset
  keys, Delete, Backspace right after a new zone, the right-click menu, [ and ]
  for the tone. Page Up / Page Down, Home, End, Q / W and the mouse wheel turn
  the pages; Ctrl+wheel zooms.
- **Messages** such as a refused Ctrl-click appear for a few seconds at the
  bottom of the screen. The usual hints of the editor are not shown there.
- **Esc or Ctrl+P** leaves: the window, its panels and the stage and tab you
  came from come back, on the page you ended on. While you draw a polygon or a
  rectangle, Esc first cancels that, as in Fill zones. In full screen, Esc does
  not remove the zone you just made; Backspace does.
- Ctrl+1 … Ctrl+6 (another stage) also end full screen and show that stage.
- **Fixed:** 1.0.95's Ctrl-click in Preview refused almost every speck ("too
  close to other ink"). It looked for specks in the finished page, where a
  background image or paper texture counts as ink. Full-screen Fill zones uses
  the editor's own clean page, so specks are found as in Fill zones.
- **Tools > Preview from the start (Ctrl+Shift+P)** is still the page reader
  with the comic book covers. It no longer has the Ctrl-click of 1.0.95.
- Output pictures are unchanged.

## 105. Full-screen Fill zones: black background, no outlines on existing zones (new in 1.0.97)

- **Black around the page** in Preview (Ctrl+P). When you leave, the page
  area gets its usual color again (gray in the light scheme, dark gray in the
  dark scheme).
- **No outlines on the zones a page already has.** When a page opens in
  full screen, its existing fill zones show only their fill: no red outline,
  and for texture zones no orange outline, feather band or cyan sample frame.
  Zones you make while you are on the page get the usual red outline, so you
  can see and adjust them. Go to another page and back, and you start again:
  then those zones count as existing too.
- Existing zones do not light up under the mouse and their corners and edges
  cannot be dragged in full screen, so they cannot be moved by accident. A
  Shift-drag that starts on one draws a new rectangle. Delete and the
  right-click menu still work on them.
- The Fill zones tab outside full screen shows every outline, as before.
- Output pictures are unchanged.

## 106. Full screen: existing zones stay without outlines; no hints over the page (new in 1.0.98)

- **Fixed:** in Preview (Ctrl+P), adding a fill zone made the outlines of the
  page's existing zones appear. After a new zone is saved, the page is built
  again from the saved zones, and some come back in another form: a "fill
  outside rectangle" zone repeats corners where its two rings meet, and a
  preset's zones start at another corner once saved. STA now recognizes a
  zone by its corners, whatever their order, so existing zones stay without
  outlines and only the zones you make are outlined.
- **Fixed:** the hint "Mouse wheel: next or previous page…" and other hints
  no longer appear at the bottom of the screen in full screen. Only the
  editor's messages do, such as a refused Ctrl-click or "applied".
- Output pictures are unchanged.

## 107. Safer saving, clearer errors, tidier source code (new in 1.0.99)

This build has no new features. It makes saving safer, following an
architecture review of the program.

- **The project file is saved safely.** Save, automatic saving and the backup
  on closing now write a new file first and replace your project only when
  that file is complete. A crash, a power cut or a full disk during saving
  leaves your previous project whole. Before, the project file was emptied
  first and then written, so a failure at that moment could destroy it.
- **Output pictures are written the same way.** A page can no longer be left
  half written and still count as finished.
- **A failed write is no longer silent.** When an output picture cannot be
  written (full disk, folder that cannot be written to, file held open by
  another program), STA shows an error that names the file, and batch
  processing stops at that page. STA first retries for about 1.5 seconds, so
  a picture viewer or virus scanner that holds a file briefly does no harm.
- **STA warns about projects from a newer build.** From this build on, the
  project file records which STA build saved it. When you open a project that
  a newer build saved, STA says so and asks "Open it anyway?", because saving
  it in the older build drops the settings that build does not know. The file
  format stays readable by earlier STA builds and by ScanTailor Advanced.
- **One extra question per project.** The first time you close a project made
  with an earlier build, STA asks to save it even if you changed nothing: the
  new record of the build makes the file differ. After one save it is gone.
- **An unexpected error while processing a page** now shows an error instead
  of closing the program.
- The status bar text of Preview (Ctrl+P) is now translated.
- **For people who build STA from source:** all source files were reformatted
  to the project's own style settings (one statement per line, lines of at
  most 120 characters). This changes layout only; a script confirmed that the
  code is otherwise identical.
- Output pictures are unchanged.

## 108. Thumbnails after a quick page turn, a log file, safer deleting, cleanup (new in 1.0.100)

- **Fixed: question-mark thumbnails on finished pages.** When you moved to
  another page while the previous one was still being written, or stopped a
  batch, a page could be finished while its thumbnail kept the question mark.
  Project info already counted such a page as up to date. STA now looks at
  the thumbnail again when a cancelled task ends. (In 1.0.99, clicking
  another stage and back made the question marks go away.)
- **New: a log file.** STA writes `ScanTailor-Alternative.log` next to its
  settings file (in this portable build: the `config\scantailor-advanced`
  folder beside the program). It records which build ran and what went wrong:
  processing errors, a scan or project that could not be read or saved, and
  the place of a crash. It holds file names of your scans but none of their
  content, never leaves your PC by itself, and stays small (two files of at
  most 1 MB). If something goes wrong, this file is the thing to send.
- **Safer deleting.** "Clear cache" in Project info now removes only the
  cache folders STA itself makes, and only when they hold nothing but files.
  Removing pages "with their output files" deletes an output file only if it
  is still the file STA wrote: one you changed afterwards, or one STA has no
  record of, stays. Whatever is left alone is noted in the log.
- **Removed:** two dialogs, a few files and four icons that nothing used any
  more; the parts for building with Qt 5, which no longer worked; and the
  packaging files and build scripts of ScanTailor Advanced, which did not
  match this program. `README.md` and `TESTING.md` in the source now
  describe STA itself.
- **For people who build STA from source:** Qt 6 is required. All 25
  automatic tests pass, including two that had always failed; they compared
  against a Qt function that changed in Qt 6 and against a Unix-style path.
- **Inside:** the plain and the dewarped render path shared 40 copied lines;
  they are now one function. The 126 test pages are pixel-identical with and
  without dewarping.
- Output pictures are unchanged. No new texts; the language files only lost
  the texts of the removed dialogs.

## 109. Default Params keeps the Wolf upper bound; consistency inside (new in 1.0.101)

- **Fixed: Default Params forgot the Wolf "Upper bound".** When you chose
  the Wolf black-and-white method in Default Params, the "Upper bound" you set
  was not saved; new pages got the standard value. Both bounds are now saved
  as you set them. This affects new pages only; pages
  you already processed keep their settings.
- **Comic book export:** the size of the finished archive is now written the
  same way as in Project info. From 100 MB up it shows no decimal
  ("245 MB" instead of "245.3 MB").
- **Inside, no visible change:**
  - The decision whether a page's output is still up to date was written
    twice, once for processing and once for thumbnails and export. It is
    now one function with its own test.
  - All your preferences (window size, last folders, section states, comic
    book defaults, recent projects and so on) are read and written in one
    place. The names in the settings file are unchanged, so your settings
    carry over.
  - The dark and light look now come from one style template; both look
    exactly as before.
  - A new automatic check makes sure every Output option can be set in
    Default Params, with a short list of options that are left out on
    purpose (for example level presets, because the right values depend on
    each scan). It found the Wolf bug above.
- 29 automatic tests pass (four new). The 126 test pages are pixel-identical
  to 1.0.100. No new texts.

## 110. Restructuring inside; safer PDF and TIFF reading (new in 1.0.102)

- **PDF import:** a page that would need more than 30,000 pixels on a side,
  or more than 600 million pixels, at the resolution you chose is no longer
  drawn. You get a message naming the page and asking for a lower
  resolution, instead of the program running out of memory. Real scans,
  even A0 at 600 dpi, are well below this limit.
- **TIFF files** that claim an impossible size in their header are refused
  before any memory is reserved for them.
- **Batch-end sound (only if you set one by hand in the settings file):**
  the command now starts directly, without a command shell, and no longer
  holds up the window while it plays. Pipes or other shell syntax in that
  setting no longer work. Without such a setting nothing changes.
- **Inside, no visible change:** the largest function of the program (the
  Output step for one page, 718 lines) is now a short outline with named
  steps; the queue that decides which page job runs next has moved out of
  the main window into its own part; merging fill zones into a scan, and
  the comic book setup page, are split into smaller parts. These make later
  changes safer; they do not change what you see.
- 33 automatic tests pass (four new, and many new cases inside the
  existing ones). The 126 test pages are pixel-identical to 1.0.101. One
  new text (the PDF message), translated into all languages.

## 111. Project and comic book handling restructured (new in 1.0.103)

- **Fixed: switching projects while comic book pages were being prepared.**
  If you opened another project (for example from the recent list) while
  the comic book export was still processing pages, the remaining pages of
  the old project could be processed with the new project's settings.
  Opening another project now stops that work first. A field you were
  editing in the comic book window is kept with the project it belongs to.
- **Inside, no visible change:** opening, saving and autosaving a project,
  inserting and relinking pages now live in one place outside the main
  window, and so does the comic book export. The Output step's files are
  sorted into folders by what they do. The fill zone editor asks for a
  project save in a regular way instead of by name.
- 35 automatic tests pass (two new). The 126 test pages are pixel-identical
  to 1.0.102. No new texts; seven existing ones moved and keep their
  translations.

## 112. Faster output, a fill zone fix and new tests (new in 1.0.104)

- **Faster output, same pixels.** Several steps of the Output stage do less
  work: the check for fill zones hidden by later ones, the gray conversion,
  the paper restoration statistics and two blur and transform steps. Batch
  output of the 126 test pages takes about 7% less time (15.2 s to 14.1 s);
  a single page is drawn 20 to 35% faster. Every output file is
  byte-for-byte the same as in 1.0.103.
- **Fixed: Backspace or Esc right after drawing a fill zone.** Drawing a
  zone saves it and builds the page again; after that, Backspace or Esc no
  longer removed the new zone unless pressed at once. The new zone can now
  be removed until you do something else.
- **Paper restoration controls say why they are off.** With Convert paper
  to grayscale turned off, the tone, white point, interior, margin and
  tolerance controls show "Turn on Convert paper to grayscale to use this."
  as their tooltip.
- **Inside, no visible change:** the automatic checks are split by area,
  wait for conditions instead of fixed times, reach the program only
  through a small test interface, and most of them now run on a generated
  test project as well, without the 126 test pages: 72 automatic tests
  pass (36 new).
- One new text, translated into all nine languages.

## 113. Batches that fit the PC's memory (new in 1.0.105)

- **Batch processing now watches memory.** Before each new page, STA
  checks how much memory it uses and how much the next page needs. It
  holds itself to a share of the PC's memory: a quarter on a PC with
  8 GB, about a third at 16 GB and half from 32 GB up. It also always
  leaves at least 2 GB free for Windows, your browser and other programs.
  When the next page does not fit, it waits for a running page to finish.
  One page always runs, so a batch never stops.
- **Small PCs come first.** On a PC with 8 GB or less, a batch uses one
  worker per processor core instead of one per thread; memory matters
  more than speed there. A 600 dpi batch in Convert paper to grayscale
  with a paper texture used 6.3 GB on a simulated 8 GB PC before; it now
  stays near 2.2 GB. Black-and-white, grayscale and color pages stay
  below 1.4 GB on such a PC.
- **The rest of the PC stays responsive.** Batch workers run at a lower
  priority, so Windows, your browser and STA's own window keep up even
  on a slow processor.
- **Faster output on larger PCs.** On PCs with 12 GB or more, STA keeps
  some of its large working memory for the next page instead of handing
  it back to Windows each time: up to 1 GB, and only while plenty of
  memory is free. Batches of Convert paper to grayscale pages run about
  5% faster. Every output file stays byte-for-byte the same as in
  1.0.104.
- The number you set in System load is still the most STA uses; the
  memory check applies on top of it. Its default now follows the rules
  above.
- No new texts. 73 automatic tests pass.

## 114. Safer closing and output files (new in 1.0.106)

These come from a second, independent review of STA's design.

- **Closing no longer loses unsaved work.** When you close a project
  that was never saved and choose Save, but then cancel the file dialog
  or the file cannot be written, the project now stays open with all
  your edits. Before, STA closed it anyway. The same holds when STA
  could not write its backup copy while closing.
- **Processing deletes only files STA wrote.** When a page is processed
  again, STA removes the files it no longer needs: the layer files of
  split output and the files of the other page split (for example
  page-003_1L.tif when the page is now one page). It now removes such a
  file only if it is still exactly the file STA wrote there. A file you
  put under such a name, or edited in another program, stays, and the
  log file names it. The old layer files also stay until the new main
  file is written, so a failed write no longer leaves a page with
  neither.
- **Split output checks the main file too.** With split output on
  (foreground and background layers), STA now also checks the main
  output file before it treats a page as done. A main file that is
  missing or was changed outside STA is made again on the next batch
  run, as was already the case without split output. Note: if you
  edited such a main file in another program, keep a copy elsewhere
  before you run a batch.
- Output pixels do not change. No new texts. 73 automatic tests pass.

## 115. Failed pages are reported as failed (new in 1.0.107)

More fixes from the second review of STA's design.

- **A failed page stops the batch.** When a page cannot be made during
  a batch, for example because its required paper background is
  missing, the batch now stops at that page and shows why, as it
  already did when a file could not be written. Before, the batch went
  on, the message disappeared, and the old output file of that page
  stayed in place without a warning.
- **Preview, Fill export and comic books no longer count a failed page
  as done.** A page that failed stays marked as not up to date, so the
  comic book export still warns about it, and Preview does not show it
  as rendered again.
- **A page canceled while it loads refreshes its thumbnail.** Before, a
  page canceled at the moment its scan was being read could keep an old
  thumbnail.
- **Opening another project starts clean.** Pages still waiting in
  Preview to be rendered again are dropped, and a pending autosave of
  the old project can no longer run after the switch. In Preview, a
  page that was removed no longer holds up the pages after it.
- Output pixels do not change. No new texts. 75 automatic tests
  pass.

## 116. Project info shows what needs attention (new in 1.0.108)

- **A status line under the title.** It says what needs attention:
  unsaved changes, pages that failed, pages that are not up to date.
  When nothing does, it says that all pages are up to date. The dates
  the project was begun and last saved are now shown once, in the
  Project section.
- **One "Needs attention" section.** It replaces the yellow warning
  box and appears only when there is something to show:
  - the project warnings as before (missing scans with Relink…,
    missing background images, mixed scan resolution, little free
    space);
  - every page that could not be made, with the reason in plain words
    (scan missing, paper background missing, texture fill failed,
    output could not be written, or another error), the stage and the
    file involved, and the time. Click the page name to open it at the
    stage where it failed. A button goes to the fix where there is one:
    Relink…, Choose background…, Open Fill zones or Open folder. With
    more than ten failed pages, they are grouped by reason;
  - the number of files in the output folder that STA kept because it
    did not write them (section 114), with Open folder.
  A page leaves the list as soon as it is made without error. The list
  covers the time the project is open; it is not saved in the project.
- **No more Exported row.** The 6 Output row of Progress now shows the
  same: for example "106 / 112 · 3 not up to date · 3 failed", with a
  bar in three colors.
- **Small fixes:** free space of a terabyte or more shows as TB
  ("2.27 TB" instead of "2328.61 GB"), and English counts read
  "14 minutes" instead of "14 minute(s)".
- New texts in all nine languages. Output pixels do not change.
  75 automatic tests pass.

## 117. Safe comic files and careful project loading (new in 1.0.109)

More fixes from the second review of STA's design.

- **Comic books, covers, kept JPEGs and Default Params profiles are
  written safely.** STA writes each of them to a temporary file first
  and replaces the old one only when the new one is complete. If
  writing fails, for example on a full disk, the previous file stays as
  it was and you get a message. Before, a failure could cost the
  earlier comic book, cover, JPEG or profile.
- **A project file STA cannot read completely is protected.** When some
  records of a project could not be read (a damaged or hand-edited
  file), STA warns when you open it, tells you how many records are
  left out, and writes them to the log file. Autosave then does not
  write that file, and the first Save to it asks: Overwrite, Save as…
  or Cancel. Saving under another name asks nothing.
- **Relinking moves the comic book paths too.** After Relink…, the
  cover images and the comic book folder follow the scans to their new
  place.
- **Counts read correctly.** "On for 1 page", "1 file", "Remove 1
  page from the project?" and similar texts in Project info, the comic
  book window, Remove pages, PDF import and Relink no longer say
  "1 pages". Dates at the start of a field begin with a capital
  ("Today 17:56").
- Behind the scenes: unused code found by the review is removed, and a
  failed texture fill is recognized by its type instead of by its
  message. Neither changes what you see.
- New and changed texts in all nine languages. Output pixels do not
  change. 78 automatic tests pass.

## 118. Relink finds paper backgrounds and comic covers (new in 1.0.110)

- **The Relink window lists more files.** Besides the scans and the
  output folder, it now lists the paper background images, the comic
  book cover images and the comic book folder, each once, with Missing
  or Found. Relink them the same way as scans: point a missing folder
  or file to its new place. When scans, backgrounds and covers moved
  together, relinking their common folder finds all of them at once.
- **Project info offers Relink for a missing background.** The
  "Background image missing" warning now has the Relink… button. A page
  that failed because its background file was moved also offers
  Relink…; a page with no background chosen still offers Choose
  background…. After the relink the page leaves the list and is made
  again on the next batch.
- No new texts. Output pixels do not change. 79 automatic tests
  pass.

## 119. Pages no longer fail when a batch starts on many workers (new in 1.0.111)

- On PCs that process many pages at once (16 or more), a batch could
  start with a few pages failing: "The output could not be written to
  …\cache\speckles\page-….tif". Several workers created the same cache
  folder at the same moment, and Windows told all but one of them that
  it had failed, although the folder was there. They now accept the
  folder and try again briefly when Windows is slow to show it. Tested
  32 times in a row with 16 workers without a failure (1 in 12 failed
  before).
- The same applies to the fill-zone and tone caches and to the comic
  book JPG folder.
- The release notes now say at the top that STA needs 64-bit Windows
  10 or 11. On Windows 7 it cannot start.
- No new texts. Output pixels do not change. 79 automatic tests pass.

## 120. The source builds for macOS and Linux (new in 1.0.112)

This build changes nothing you can see on Windows. It prepares the source
code for people who build STA themselves on a Mac or on Linux. None of it
has been tried on a Mac or a Linux PC yet.

- **Memory and processor cores are read on macOS and Linux too.** Until
  now STA knew them only on Windows; elsewhere the batch memory limit and
  the rules for PCs with 8 GB were switched off.
- **The Mac shows its own keys.** Where a text says Ctrl or Alt, the Mac
  shows ⌘ and ⌥, in every language, because those are the keys that work
  there.
- **"Show in Explorer"** is "Show in Finder" on the Mac (with the file
  selected) and "Show in File Manager" on Linux.
- **A real Mac app:** the build makes an .app with its own icon and the
  translations inside, keeps the settings outside the app, and opens a
  project you double-click in the Finder. The batch end sound uses a Mac
  system sound.
- Windows-only parts of the tests are skipped on other systems, and the
  README explains how to build on macOS and Linux.
- Four new texts in nine languages (only used on the Mac and on Linux).
  Output pixels do not change. 79 automatic tests pass.

## 121. Built and tested on macOS and Linux (new in 1.0.113)

STA now builds and passes all its automatic tests on Linux (Ubuntu) and on
macOS (Apple Silicon), checked on GitHub's machines for every change. It has
not yet been used on a real Mac or Linux desktop.

- **Default Params adapts to the font.** With a wider font (as on Linux and
  the Mac) the window widens itself so its pages need no sideways scrolling.
  On Windows it looks the same as before.
- Build fixes found on Linux and macOS: a stray backslash in two texts of the
  Relink window (the texts read the same), the Mac's missing AGL framework
  with Qt 6.8, and OpenCV 4 from Homebrew on the Mac.
- Several tests now check the same things on every system, for example with
  the wider fonts and the Mac's Shift+wheel.
- The README lists the packages for building on Ubuntu with its own Qt.
- No new texts. Output pixels do not change. 79 automatic tests pass.

## 122. Facing pages in the thumbnail list (new in 1.0.114)

The thumbnail list can now show the pages as a book lies open, so facing
pages can be compared at a glance: margins, alignment, cropping, content
position and page size.

- **Three layouts.** The layout button in the thumbnail toolbar now steps
  through One column, Facing pages and Grid; its icon shows the current one.
  Facing pages is also in the right-click menu of the thumbnail list, and in
  Settings as "Thumbnail layout". The choice is remembered; your earlier
  one-column or grid setting carries over.
- **The layout.** Page 1 stands alone on the right, then pages 2|3, 4|5 and
  so on, each pair touching a thin line down the middle. In a right-to-left
  project it is mirrored. The panel widens to fit a pair (up to half the
  window); a wider pair scrolls sideways. Thumbnail sizes do not change.
- **Natural order only.** Pairs only mean something in book order. When the
  list is sorted another way, reversed, or filtered to some of the pages,
  Facing pages pauses: the list shows one column and a bar at the top says
  why, with a button to go back to natural order (or all pages). It resumes
  by itself.
- It works in every stage. In Fix Orientation and Split Pages the scans are
  paired, which suits single-page scans; with two-page scans, switch it off.
- Selection, menus, drag and drop and Previous/Next work as before. It is a
  view only: the project, processing and output do not change.
- Translated into the 9 languages. Output pixels do not change. TESTCOUNT
  automatic tests pass.

## 123. Fixes from ScanTailor Advanced's open pull requests (new in 1.0.115)

STA is based on ScanTailor Advanced 1.2.1, and several fixes proposed for it
since then apply to STA too. They were written again for STA's code, each with
a check.

- **Holding Page Up or Page Down** keeps turning pages, as the arrow keys do
  (also Q and W, and their Shift forms for selected pages).
- **Older projects open.** Projects and saved Default Params profiles from
  ScanTailor Advanced 1.0.x and 1.1.x (project format 3) were refused; they
  open now. Their pages keep slant (oblique) correction off, as they were
  made. STA still saves in format 4.
- **Large JPEG and PNG scans load.** Qt refused to read an image over 256 MB
  in memory (about 8,000 x 8,000 pixels in color), so an A3 color page at
  600 dpi got no image. The limit is now 2 GB. TIFF was never affected.
- **No blank page with dewarping** when the page box runs along the edge of
  the scan (typically the right half of a two-page scan).
- **Content box and page box.** With page detection on, print outside the page
  box (a strip of the facing page) could stretch the content box to the page
  box's edge, and on scans with a different horizontal and vertical dpi the
  detection could cut off content. Projects without page detection are not
  affected.
- **Batch runs on large projects** no longer risk a rare crash or hang from the
  deviation highlighting being read and written at the same time.
- **Faster stage switching**: page icons in the thumbnail list are drawn once
  and kept.
- Two fixes for people who build STA themselves: a seed-fill detail that only
  mattered for images with different row widths, and Linux release builds no
  longer tuned to the build machine's processor (packages crashed with
  "Illegal instruction" elsewhere); ENABLE_NATIVE_ARCH turns it back on.
- No new texts. TRS output pixels do not change. 82 automatic tests
  pass.

## 124. File choosers no longer freeze (new in 1.0.116)

- **Relink folder**, **Relink file** and **Files to insert** (Insert before,
  Insert after, Insert here) could hang STA for good: the window opened empty
  and STA said "Not Responding". These choosers asked Windows for each file's
  icon, and Windows loads Explorer add-ons into STA for that. One of them,
  SageThumbs, deadlocks while it loads. The choosers now show STA's own file
  and folder icons and never ask Windows, so no add-on is loaded. They work as
  before; files just all get the same plain icon.
- No new texts. TRS output pixels do not change. 83 automatic tests pass.

## 125. The thumbnail panel stays in view on laptops (new in 1.0.117)

- **Maximized on a laptop screen**, STA grew wider than the screen when a
  project opened, and the thumbnail panel ended up past the right edge. You
  had to drag the divider and switch maximize off and on, every time STA
  started. It happened on screens narrower than about 1,476 pixels after
  Windows scaling (for example 1920 pixels at 150%, or 1366 pixels at 100%).
  The window now keeps the screen's width.
- **Panel widths remembered on a big monitor** no longer leave a laptop's
  page area a sliver: when the two side panels together would take more than
  two thirds of the window, both shrink in proportion.
- No new texts. TRS output pixels do not change. 84 automatic tests pass.

## 126. Relinking a moved project (new in 1.0.118)

- **Relink folder… lists folders only.** With files shown, it was natural to
  open the folder with the scans, pick a file and find Choose grayed out.
  Now open the folder and click Choose: with nothing picked, Choose takes the
  folder that is open. Picking the folder from its parent works as before.
- **The output folder no longer counts as missing.** It rarely moves along
  with a project. When only the output folder itself is missing (the folder
  it belongs in exists), the Relink files window shows it as "Will be
  created" with a green bar, and STA creates it when you click OK. An output
  folder whose parent is missing too stays "Missing" and is never created,
  so a path from another PC does not leave stray folders.
- One new text, translated in all nine languages. TRS output pixels do not
  change. 85 automatic tests pass.

## 130. OpenCV uses the processor's fast instructions (new in 1.0.122)

- **The Windows OpenCV was built without its processor speed-ups** (SIMD:
  one instruction works on 16 or 32 pixels at once). Every OpenCV step ran
  one pixel at a time. That is why the Mac version, whose OpenCV has them
  on, was so much faster at the same work. `opencv_core4.dll` and
  `opencv_imgproc4.dll` are now built with them on: the same OpenCV 4.14
  with the same functions.
- **Textured fill is about 18% faster.** Ten damaged Railroad Stories pages
  at 300 dpi: 431 ms per page before, 352 ms now (one worker on one
  thread); four workers on four threads: 2.1 s before, 1.8 s now. Memory
  use is the same.
- **Not exactly the same pixels.** Rounding inside OpenCV differs slightly
  with the fast instructions:
  - TRS: 346 of 741 million pixels change, by at most 6 gray levels;
    nobody can see this;
  - a page with a large textured fill can, when it is rendered again, get
    its paper grain laid out differently inside the filled area. It looks
    just as good; text and pictures do not change. Pages you already
    rendered stay as they are until you render them again.
- **Mac test fix:** `binary_dilation_checks` failed on a Mac with 1.0.121
  although every mask was right: OpenCV there was fast enough to break the
  check's speed rule. The check now tests which method is chosen; times
  are only printed.
- No new texts. 86 automatic tests pass.

## 129. Faster textured fill and paper cleanup (new in 1.0.121)

- **Textured fill is much faster, with exactly the same result.** Most of
  its time went into growing two masks around the repair, done in a slow
  way. They are now grown with a method that gives the same pixels in a
  few milliseconds. On ten damaged Railroad Stories pages at 300 dpi:
  - one worker on one processor thread: 46.4 s before, 5.7 s now;
  - four workers on four threads (like a 4-core PC): 12.0 s before,
    2.0 s now;
  - this test PC with all 32 threads: 10.7 s before, 5.6 s now.
  The output files are byte for byte the same as in 1.0.120.
- **Several workers no longer slow each other down.** With four workers a
  page used to take three to five times as long as alone; now about 15%
  longer. How many threads your PC has matters far less.
- **Torn corners reuse the zone's paper sample** instead of preparing and
  cleaning it again.
- **Paper restoration's hole detection is faster too:** about 0.5 s less
  per page on one thread at 300 dpi, and up to 9 s less at 600 dpi, with
  the same result.
- No new texts. TRS output pixels do not change. 86 automatic tests pass.

## 128. Damaged covers, folded sections and the Fill preset dialog (new in 1.0.120)

- **A damaged cover file is shown as damaged.** A cover file can exist and
  still be broken, for example when a copy stopped halfway. Its tile in
  Tools > Create comic book file now says "can't be read" in orange, like
  "file missing", instead of showing an empty picture with its normal
  label. Creating the comic book file stops before it starts and names the
  file: replace it, or leave that slot empty. Relinking still only checks
  that the files are there.
- **Folded sections no longer show options that do not belong.** In
  Output, a page in Color to Grayscale mode grays out Image preparation.
  Switched to Color, the section showed all four options, also the three
  that are only for black and white. The same could happen in any panel
  after folding a section and then changing the mode. Now only the options
  for the current mode appear when a section opens.
- **The Fill preset dialogs no longer show see-through for a moment.**
  Save as fill preset, Add, Replace, Rename and Delete in the full-screen
  Fill zones editor: the editor now finishes its drawing before the dialog
  opens, so the dialog appears fully drawn.
- New texts are translated in all nine languages. TRS output pixels do not
  change. 85 automatic tests pass.

## 127. Cover order and a first Mac package (new in 1.0.119)

- **Comic book covers keep their number order on every system.** Cover
  files without a telling word in their name (front, back, fc, bc...) fill
  the free slots in number order: "scan 2" before "scan 10". On Linux with
  the plain "C" language setting, "scan 10" came first. The covers now use
  the same order as the pages of a project, upper and lower case ignored.
  On Windows the order stays the same for usual file names.
- **A first package for Macs with Apple Silicon** (macOS 26 or newer) is
  made with packaging/macos/package.sh on a Mac. It is a separate zip; this
  Windows package does not change because of it.
- **The automatic checks run on Mac and Linux as well.** The comic book
  check no longer needs WinRAR: it reads the CBR and CBZ files back with
  whatever independent programs the system has (WinRAR, tar, unrar, unzip,
  ditto). Two checks that sometimes failed on slow machines now wait for
  the thumbnail list to finish its layout.
- No new texts. TRS output pixels do not change. 85 automatic tests pass.

## What changes in your files

- **Output pixels:**
  - Pages with **Auto** oblique get new oblique values, so their output
    changes. On Thrilling Ranch Stories with Auto oblique switched on for every
    page, 81 of 126 pages get an oblique, at most 1.29°. Picture and ad pages
    stay at 0.
  - Pages with a manual oblique, or no oblique, are unchanged.
- **Fill zones:**
  - an inverse zone is saved like a joined zone, as one polygon with a hole;
  - a new Alt-drag zone is saved as a full texture fill, so its output pixels
    differ from what earlier builds made for the same drag;
  - new automatic texture zones (Alt-drag, spots, presets) get different paper
    samples;
  - pages that got a texture preset through Apply To find their paper again
    when exported, so their output changes on the next export. Full-texture
    presets on those pages also stop being grain only;
  - full-texture zones with more than one sample render with a more even tone
    (section 9), and texture fills over torn corners or near white specks on
    tinted paper can change slightly (section 10; Big-Book pages 13 and 22:
    at most 4 levels; page 23: a light corner patch is gone);
  - every texture fill looks a little different in 1.0.5: samples are cleaned
    and patches mirrored (section 11). Pages with texture fills render once
    more because the texture version tag changed;
  - **1.0.18:** every texture fill takes its tone from the paper around the
    zone (section 25), so pages with texture fills look different, mostly near
    page edges. Pages with texture fills render once more because the texture
    version tag changed (v10 to v11). Pages without texture fills are unchanged;
  - **1.0.19:** zones that search for samples automatically (presets applied
    with Apply To, automatic zones, samples that fell off the page) can get
    different samples, so their texture changes; on pages like Frontier 23 the
    tone changes too (section 26). The texture version tag changed (v11 to v12),
    so pages with texture fills render once more;
  - **1.0.25:** texture fills whose sample differs in tone from the paper around
    them now take that paper's tone (section 32). On the Big-Book copy most
    pages change by 1 to 2 levels in under 1 % of their pixels. The texture
    version tag changed (v12 to v13), so pages with texture fills render once
    more;
  - the samples stored in your zones are kept as they are.
  - **1.0.36 (project file):** a new project records when it was begun, as a
    "created" attribute on the project element. Older projects are not given
    one: the window shows an estimate from the project's oldest file, marked
    estimated, and saving does not add it, so an unchanged older project
    does not ask to be saved. Other ScanTailor versions ignore the attribute.
  - **1.0.37 (project file):** the comic book settings (covers, names, JPG
    settings, format, file name, ComicInfo fields) are stored in a new
    <comic-book> element, with cover paths relative to the project where
    possible. It is written only once you change something in the comic book
    window, so projects that never use it stay exactly as they were and do not
    ask to be saved. Other ScanTailor versions ignore the element. JPG profiles
    are stored in STA's settings, not in the project.
  - **1.0.41 (project file):** <comic-book> keeps the folder and the name
    pattern of the comic book file (folder, filePattern) instead of one file
    path, and the month. A project set up with 1.0.37 to 1.0.40 is read as
    its folder plus its name; saving it writes the new form.
  - **1.0.43 (project file):** <comic-book> may have spaces="remove",
    "underscore" or "hyphen", and its <jpeg> projectDpi="1"; both only when
    used.
  Nothing else about saved fill zones changes.
- **Output files (1.0.20):** while you work in Fill Zones, the page's output
  file is now written shortly after each fill edit instead of when you return
  to Output. Its pixels are the same as an Output render.
- **Project file:** pages with a placed frame get a `<frame …/>` element in
  their Deskew settings. Pages without one are written as before. Plain 1.0.4
  drops the element when it saves.
- **Default Parameters profiles:** "Open in Frame view" is stored as
  `frameView="1"` only when ticked.
- **Application settings:** 1.0.21 stores the Solid / Textured choice for new
  fill zones (fillZones/texturedNewZones).
- The new labels are in English in every language.
