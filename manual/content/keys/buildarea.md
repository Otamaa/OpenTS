---
key: BuildArea
summary: Outlines the ground open to the structure being placed.
see_also: [BuildAreaDashed, PlacementPreview]
when_omitted:
  kind: value
  value: "yes"
---

While a structure is being placed, `BuildArea=yes` outlines in green the cells covered by a position that is in build range, unshrouded, buildable terrain and free of structures. The outline lies on the ground and grows as new structures extend the build range.

Units are ignored, so a placement inside the outline is refused while a unit stands in the way. Cloaked or fogged structures of players who are not allies do not cut holes in it. Building upgrades have no outline. For walls, range measured from another wall section is not outlined.

The game controls dialog has the same switch, and accepting the dialog saves the choice to `sun.ini`.
