# Asset manager

Press Ctrl+Shift+M in game to open or close it. The game keeps running. Rebind it as
`AssetManager` in the keyboard options.

## Where to put files

The game creates these folders under the data directory at startup.

| Folder            | Contents                                        |
|-------------------|-------------------------------------------------|
| `assets/mix`      | Extra `.MIX` archives, mounted at startup       |
| `assets/rules`    | Rules, art and other INI files                  |
| `assets/maps`     | Maps                                            |
| `assets/shapes`   | `.SHP`, theater tiles                           |
| `assets/voxels`   | `.VXL`, `.HVA`                                  |
| `assets/palettes` | `.PAL`                                          |
| `assets/images`   | `.PCX` and other pictures                       |
| `assets/audio`    | `.AUD` and music                                |
| `assets/movies`   | `.VQA`                                          |
| `assets/misc`     | Anything else                                   |
| `assets/names.txt`| One file name per line, to label mix entries    |

- The folder names only organize files: a file is found by name in any of them.
- A file here replaces the same name inside any mix.
- In `assets/mix`, the archive whose name sorts last is searched first.
- Keep one copy of a name. A loose copy in the data directory wins over `assets/` for
  streamed reads, while `assets/` wins for data the game takes by pointer.
- Restart after replacing a file the game has already loaded.
- Every multiplayer participant needs the same files, or the match can desync.

## Markers

`[open N | held N | requests N | reads N]`. The Help button in the window explains them.

## Palettes

SHP and VXL previews default to Auto: cameo, mouse, animation, theater or unit palette,
following the current theater. It is a guess from the file name and animation types.
The list also offers every palette the game has loaded.

## Keep unloaded assets in memory

Data the game unloads from now on is kept until the program ends. A 32-bit build can
run out of address space after many side or theater changes.

## Save and load

The asset manager writes nothing into saved games. A save made with replaced files
loads with whatever files are present at that time.

## AssetRef

`asset/assetref.h` names an asset and looks its address up again after any archive changes.
Use the pointer at once and do not store it. The mix palettes and the
shapes fetched once per run use it. Fonts and the mouse cursor, whose pointers other code
keeps, use `AssetResolver::Keep`, a private copy that is never freed.

## Limits

- Files read directly from disk are not tracked, such as the `ui/` textures and the
  Debug build's loose `MOUSE.SHP`.
- A mix inside a mix that is not mounted is not expanded.
- MIX archives store name hashes, so an unknown entry shows as `#XXXXXXXX`.
- Previews cover text, palettes, SHP, PCX, PNG, TGA, JPEG, BMP, VXL, AUD, WAV, OGG, MP3, FLAC and hex.
  VXL previews have no HVA placement or lighting. VQA has no preview.
