# GPU port, step 3a: ground preview

Copy these files over your step 2 tree, reconfigure CMake (new source files) and build.

    [Video]
    GPUTerrainPreview=yes   ; default no

The right half of the battlefield is then drawn by the GPU: explored ground tiles with
their cliff overhangs and cell lighting, and nothing else. Units, buildings, overlays,
smudges, shroud edges, fog and spotlights are hidden there. The left half is the game's
own drawing. This is a comparison tool, not a way to play.

Needs Direct3D 11, Vulkan or OpenGL (not Direct3D 12).

## What to check

1. Ground lines up across the middle of the battlefield, at several scroll positions.
2. Colors match on both sides, in day and tinted lighting and in an ion storm.
3. Cliffs and ramps overlap the same way on both sides.
4. Load a second map of a different theater in the same session.
