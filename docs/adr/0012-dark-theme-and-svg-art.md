# 0012. Dark theme via the Fusion palette; SVG art rules

- **Status:** Accepted
- **Date:** 2026-12-07

## Context

The UI is dark by default. Native styles differ between Windows and Linux and
ignore custom palettes in places. Pictures of plumbing parts and fixtures must
stay readable on the dark background and at small sizes. The approach is ported
from Electricity ([ADR 0007](0007-porting-from-electricity.md)).

## Decision

### Theme

- Use the **Fusion** style on every platform, with two palettes: dark (the
  default) and light. The Settings menu switches them and the choice is saved
  as `theme`.
- Colours are defined once in `src/app/theme.cpp`.
- Colours that carry meaning, like cold and hot water, leaks and the tutorial
  ring, are the same in both themes. Each is added there as a named function
  by the feature that needs it.
- A style sheet is used only for what the palette can't express.

### SVG art

- Original drawings of generic devices: no logos, brand marks or copied
  catalog images. Brand and model are catalog text.
- One file per part or fixture type, embedded through the Qt resource system.
- Readable at 32 px on both themes: mid-to-light bodies with a dark outline at
  least 1.5 units wide.
- No text baked in, since labels are drawn by the app and translated.
- Connection points come from the catalog, not from the drawing.
- Only the SVG Tiny 1.2 features Qt Svg supports: no filters, CSS or embedded
  raster.
- A GUI test renders every picture at 32 px on both themes (F04).
- The catalog's geometry and folder layout are F04's decision.

## Rejected alternatives

- **Native styles** — dark mode is inconsistent, especially on Windows 10.
- **A full style-sheet theme** — it is large and fights the palette.
- **Raster art** — it blurs when zoomed and adds weight.

## Consequences

- One look on Windows and Linux.
- Stable screenshots.
- The art is reviewable as text.
