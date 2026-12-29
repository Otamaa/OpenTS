# Stage 1: clean base

Keeps the scale filters ported from Tiberian Sun Definitive Edition. Removes the interface
separation and the GPU ground preview, which were not taken from that project.

Apply ONE of these on top of your current tree:

- `git apply --ignore-whitespace OpenTS-stage1.patch`  (keeps your other edits)
- or copy the zip over the tree, then delete the files listed in DELETE.txt

Then reconfigure CMake (source files were removed) and build Release.

Settings under [Video] in SUN.INI:

    ScaleFilter=None|CatmullRom|Lanczos2|xBR|xBRNoBlend|xBRZ
    Sharpness=0..100

The filters take the whole frame. FilterBattlefieldOnly, FilterSharpMarkers and the
GPUTerrain keys no longer do anything.
