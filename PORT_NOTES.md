# GPU scale filters: how to build and test

Build as usual (see docs/BUILDING.md), after fetching the submodules at the OpenTS pins.
The first build also compiles bgfx's shaderc.

Set in SUN.INI, then restart the game:

    [Video]
    ScaleFilter=xBRZ     ; None, CatmullRom, Lanczos2, xBR, xBRNoBlend, xBRZ
    Sharpness=0          ; 0 to 100; applies to None, CatmullRom and Lanczos2
    Renderer=1           ; Direct3D 11

Filters act only when the frame is enlarged, so pick a game resolution below the window size.
The debug log prints "ScaleFilter is ..." and "Video: renderer is ...".

Direct3D 12 presents without filters. HQ2x, HQ4x and the fork's sprite, terrain, lighting,
voxel and weather rendering are not ported.
