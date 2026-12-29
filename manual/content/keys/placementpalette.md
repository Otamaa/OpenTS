---
key: PlacementPalette
summary: Palette that colors the placement preview of a structure.
see_also: [PlacementPreview, PlacementShape]
when_omitted:
  kind: behavior
  description: The preview uses the player's house colors, or the terrain palette with TerrainPalette=yes.
---

Set `PlacementPalette=` in a structure's art section to a palette file name with its extension, such as `GHOST.PAL`. The preview is drawn with that palette and no house color. A file that cannot be found leaves the usual colors.
