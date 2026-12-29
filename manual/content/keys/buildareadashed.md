---
key: BuildAreaDashed
summary: Dashes the build area outline and runs it over slopes.
see_also: [BuildArea]
when_omitted:
  kind: value
  value: "no"
---

`BuildAreaDashed=yes` draws the [build area](/keys/buildarea/) outline dashed and takes slopes into it. Overlay that cannot be built over is still left out. A structure that needs flat ground is still refused on a slope inside the outline. The setting does nothing while `BuildArea=no`.

The game controls dialog has the same switch, labelled Dashed Area.
