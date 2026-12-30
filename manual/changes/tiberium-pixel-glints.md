---
title: Add configurable glints to Tiberium cells
category: feature
release: 0.3.0
targets:
- type: key
  id: PixelFX
  effect: added
- type: key
  id: PixelFXColor
  effect: added
- type: key
  id: PixelFXDimColor
  effect: added
credit: [gibbo101]
---

A Tiberium type that sets `PixelFX=yes` shows glints on its cells, colored by `PixelFXColor` and `PixelFXDimColor`. The effect is ported from the Yuri's Revenge reconstruction in ra2-decomp.

Saves made before this change do not load.
