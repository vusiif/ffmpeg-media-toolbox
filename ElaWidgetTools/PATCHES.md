# Vendored Patches to ElaWidgetTools

`ElaWidgetTools/` is vendored from upstream [Liniyous/ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools) (MIT License, see `ElaWidgetTools/LICENSE`) and originally imported in commit `b58f46e` (`refactor: migrate UI from QML to Qt Widgets with ElaWidgetTools`).

In accordance with `AGENTS.md`, only minimal, targeted local patches are maintained on top of the vendored snapshot.

## Applied Patches

### 1. Commit `a885314` — Theme animation robustness and instant theme switching
- **Full SHA:** `a88531417d5606c8b4a4f2ef9da43d12b96eca3d`
- **Commit message:** `fix(core): harden async probing, job queue concurrency, and theme switching`
- **Touched files:**
  - `ElaWidgetTools/Development/ElaThemeAnimationWidget.cpp` (+16 / -15)
    - Guard `paintEvent()` with an early return when `_pOldWindowBackground.isNull()`.
    - Replace the offscreen `CompositionMode_SourceOut` intermediate `QImage` allocation with a direct `QPainterPath` subtraction (`fullPath.subtracted(circlePath)`) clip reveal of `_pOldWindowBackground`.
  - `ElaWidgetTools/private/ElaWindowPrivate.cpp` (+12 / -0)
    - In `onThemeReadyChange()`, when `_pThemeChangeTime <= 0`, toggle `eTheme->setThemeMode(...)` immediately and skip creating `ElaThemeAnimationWidget`.

### 2. Commit `1bc643c` — Dark theme checkbox rendering and scroll animation tuning
- **Full SHA:** `1bc643c1451394d1a5f6b263b5903dff0f2b7285`
- **Commit message:** `fix(ui): resolve dark theme checkbox text color and optimize scroll/click animation responsiveness`
- **Touched files:**
  - `ElaWidgetTools/Development/ElaCheckBoxStyle.h` (+1 / -0)
  - `ElaWidgetTools/Development/ElaCheckBoxStyle.cpp` (+86 / -1)
    - Override `drawPrimitive()` to render `QStyle::PE_IndicatorCheckBox` consistently with Ela theme colors (unchecked border/hover fill, checked primary fill, checkmark glyph, and indeterminate bar).
    - Vertically center the indicator rect in `drawControl()` and scale the checkmark glyph relative to `checkRect.width()`.
    - Handle `QStyle::CE_CheckBoxLabel` explicitly using `BasicText` / `BasicTextDisable` theme colors so checkbox labels stay legible in dark mode.
  - `ElaWidgetTools/ElaCheckBox.h` (+9 / -0)
  - `ElaWidgetTools/ElaCheckBox.cpp` (+27 / -0)
    - Track `_themeMode`, subscribe to `ElaTheme::themeModeChanged`, and sync `WindowText` / `Text` / `ButtonText` palette colors via `_onThemeChanged()`.
    - Guard `paintEvent()` to re-apply the palette if `WindowText` diverges from `ElaThemeColor(_themeMode, BasicText)`.
  - `ElaWidgetTools/ElaScrollBar.cpp` (+2 / -2)
    - Tune smooth scroll animation curve and duration from `QEasingCurve::OutSine` / `300ms` to `QEasingCurve::OutQuad` / `120ms`.
