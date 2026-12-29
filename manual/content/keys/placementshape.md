---
key: PlacementShape
summary: Shape drawn as the placement preview of a structure.
see_also: [PlacementPreview, PlacementPalette]
when_omitted:
  kind: behavior
  description: The preview uses the structure's own image and bib.
---

Set `PlacementShape=` in a structure's art section to the name of a shape file, without `.SHP`. Its first frame is drawn in place of the structure's image and bib, centered as the image would be. A file that cannot be found leaves the structure's own image. The theater naming used for other building art applies.
