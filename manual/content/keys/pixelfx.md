---
key: PixelFX
scope: tiberium
label: Tiberium glints
see_also: ["PixelFXColor", "PixelFXDimColor", "system:tiberium"]
when_omitted:
  kind: value
  value: "no"
---

`PixelFX=yes` shows single-pixel glints on cells that hold this Tiberium type. Each glint fades from [`PixelFXDimColor`](/keys/pixelfxdimcolor/) to [`PixelFXColor`](/keys/pixelfxcolor/) and back, then restarts at another position in the cell after a random delay of up to about four seconds.

A cell shows no glint while it is shrouded or fogged, while an object occupies it, or while a bridge deck covers it. No glints are drawn at the lowest detail level.
