# Qt Widgets Project Rules

This project uses Qt 6.11 / 6.12 Widgets with CMake. The UI framework is
ElaWidgetTools (vendored at `ElaWidgetTools/`, MIT licensed, see
`ElaWidgetTools/LICENSE` and `ElaWidgetTools/PATCHES.md`).

## UI framework rules

1. Main window derives from `ElaWindow`. Pages are plain `QWidget` pages
   registered via `addPageNode()` / `addFooterNode()`.

2. Prefer Ela controls (`ElaText`, `ElaPushButton`, `ElaComboBox`,
   `ElaLineEdit`, `ElaSpinBox`, `ElaCheckBox`, `ElaProgressBar`) over stock
   widgets for visible UI chrome.

3. `ElaWidgetTools/` is vendored third-party code. Patches to it are allowed
   (that is the point of vendoring), but keep them minimal and mechanical
   (e.g. Qt 6.11 / 6.12 API compatibility) and record them in
   `ElaWidgetTools/PATCHES.md`. Never reformat unrelated code in it.

4. On startup: `eApp->init()` must be called before any Ela widget is created.

## Build-system rules

- `ElaWidgetTools` is added via `add_subdirectory(ElaWidgetTools)` and linked
  as `Ela::WidgetTools`.
- `Qt6::WidgetsPrivate` is required by ElaWidgetTools and must stay in
  `find_package`.
- The Ela shared library is copied next to the executable by a POST_BUILD
  command. Keep it when touching deploy logic.
- MSVC needs `/utf-8` (already set in CMakeLists) because sources contain
  non-ASCII text.

## Directory structure

```
src/            → C++ (backend + UI)
  main.cpp      → Application entry point
  animation/    → Animated GIF / WebP / APNG engine
  app/          → MainWindow, RecentFiles, pages/, dialogs/, widgets/
    dialogs/    → 8 Studio dialogs (ABCompare, AudioTag, Filter, Gif, LosslessCut, Pip, Subtitle, VideoQuality)
    pages/      → Top-level pages (+ batch/, convert/, image/, repair/, video/ subcomponents, plus SynergyPage)
    widgets/    → Custom widgets (VideoPlayerWidget, DamageTimelineSlider)
  audio/        → Audio tag and cover art engine
  batch/        → Batch export matrix and folder watcher service
  compositor/   → Multi-track PiP / split-screen compositor
  conversion/   → Remux and stream-copy policy
  cut/          → SmartCut engine and staged export builder
  ffmpeg/       → FFmpeg locator, capabilities, command builder, and process layer
  filters/      → Media filter studio engine
  i18n/         → LanguageManager and TrId.h
  jobs/         → Job model, list model, and concurrent queue
  magick/       → Optional ImageMagick locator and command builder
  media/        → Media probing, corrupted video scanner, and player navigation
  output/       → Output size estimation and naming templates
  pipeline/     → Batch pipeline definitions and template manager
  presets/      → Transcode preset manager
  quality/      → VMAF / SSIM / PSNR quality evaluator
  repair/       → Untrunc locator/process and media salvage engine
  subtitles/    → Subtitle engine and Whisper pipeline
  synergy/      → Dual-engine FFmpeg x ImageMagick synergy builder
docs/           → Audit reports and engineering review notes
ElaWidgetTools/ → Vendored UI framework (MIT, local patches documented in PATCHES.md)
i18n/           → Translation files (.ts)
tests/          → 27 Qt Test (Qt6::Test) suites
.github/        → GitHub Actions CI workflows
Others/         → External UI references / optional untrunc binaries (not tracked/built)
```

## i18n

- Use `trId("key")` (from `src/i18n/TrId.h`) for all translatable strings.
  Do NOT use `qtTrId`/`qsTrId`: with this project's .ts/.qm setup they do
  not resolve. `trId()` looks up `QCoreApplication::translate("Main", id)`.
- Translation files: `i18n/ffmedia_en.ts`, `i18n/ffmedia_zh_CN.ts`.
  Convention: every `<message>` lives in context `Main` and its `<source>`
  equals its id. Keep this shape when editing .ts files by hand.
- `LanguageManager` installs the translator at construction (before any UI
  is built) and reloads on language change; `MainWindow::retranslateUi()`
  then refreshes all page texts.

## UI rewrite in progress

The project was migrated from QML to Widgets. Backend classes in
`src/ffmpeg`, `src/media`, `src/jobs` are shared with the old QML UI and
still carry `Q_PROPERTY`/`Q_INVOKABLE` declarations; these are harmless and
may be pruned lazily.
