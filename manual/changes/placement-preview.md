---
title: Preview structures and buildable ground while placing
category: feature
release: 0.3.0
targets:
- type: key
  id: PlacementPreview
  effect: added
- type: key
  id: BuildArea
  effect: added
- type: key
  id: BuildAreaDashed
  effect: added
- type: key
  id: PlacementShape
  effect: added
- type: key
  id: PlacementPalette
  effect: added
- type: key
  id: PlacementTranslucency
  effect: added
- type: key
  id: PlacementOffset
  effect: added
- type: key
  id: PlacementOffset3D
  effect: added
credit:
- OpenTS contributors
---

Placing a structure now shows it see-through under the pointer and outlines the ground open to it. `PlacementPreview` and `BuildArea` under `[Options]` in `sun.ini` switch each off, and `BuildAreaDashed=yes` selects a dashed outline that includes slopes. The game controls dialog has all three. A structure's art section can set the preview's `PlacementShape`, `PlacementPalette`, `PlacementTranslucency`, `PlacementOffset` and `PlacementOffset3D`. An upgrade is previewed where it would be attached to its host.
