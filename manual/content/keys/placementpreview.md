---
key: PlacementPreview
summary: Shows the pending structure see-through under the pointer while placing.
see_also: [BuildArea, PlacementShape, PlacementPalette, PlacementTranslucency]
when_omitted:
  kind: value
  value: "yes"
---

While a structure is being placed, `PlacementPreview=yes` draws it see-through under the pointer, fainter when its footprint is not accepted. `PlacementPreview=no` hides it. [`BuildArea`](/keys/buildarea/) controls the outline of the build area separately.

Turrets and building animations are not part of the preview, and walls have none. A structure's art section can change its [shape](/keys/placementshape/), [palette](/keys/placementpalette/) and [translucency](/keys/placementtranslucency/).

The game controls dialog has the same switch, and accepting the dialog saves the choice to `sun.ini`.
