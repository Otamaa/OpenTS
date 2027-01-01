# Asset manager

Press Ctrl+Shift+M in game to open or close it. The game keeps running. Rebind it as
`AssetManager` in the keyboard options.

## Where to put files

The game creates these folders under the data directory at startup.

| Folder            | Contents                                        |
|-------------------|-------------------------------------------------|
| `assets/mix`      | Extra `.MIX` archives, mounted at startup       |
| `assets/pak`      | `.otspak` archives, mounted at startup          |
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

## Pak archives

An `.otspak` is a zip file with another extension. Stored and deflated entries work;
encrypted ones do not.

- The search order is loose files, then paks, then mixes.
- The pak whose name sorts last wins.
- Folders inside a pak only organize files. A file is found by name.
- A `.MIX` inside a pak is skipped.
- A file is unpacked when first used and stays in memory.
- An `otspak.json` at the root of the zip may give a version: `{ "version": "1.2.0" }`.
  The version is shown, not compared. A missing or bad manifest does not stop the mount.
- The Paks tab lists each pak, newest first, previews its files and shows which copy wins.

## PNG art

PNG art is used where its `.PNG` name is asked for. It never replaces an SHP or PCX name.
Put the files in a pak, or loose in `assets/shapes` and `assets/images`.

| You ask for               | You provide                                                  |
|---------------------------|--------------------------------------------------------------|
| `Cameo=MYICON.PNG`        | `myicon.png`, or `myicon_0000.png`, `myicon_0001.png`, ...   |
| `Image=MYUNIT.PNG`        | `myunit_0000.png`, ... and a `[MYUNIT.PNG]` art section      |
| A PCX name in an INI      | the `.png` itself                                            |

- Sprites and cameos must be indexed PNGs. The indices are used as they are, index 0 is
  transparent, and colors come from the game palette. House color indices work.
- Frames share one size, count up from `0000`, and replace a single PNG of the same name.
  Shadow frames are ordinary frames.
- Pictures may be indexed (8 bit) or RGB/RGBA (24 bit, alpha dropped).
- Names are limited by the 24 byte INI string, extension included.
- `NewTheater=yes` still changes the second letter of the name, so provide that file.
- Art whose name is fixed in code, such as `SELECT.SHP`, cannot use PNG.
- If nothing provides a name, or it cannot be built, the log says so and the art is missing.

## PNG art

PNG art is used where its `.PNG` name is asked for. It never replaces an SHP or PCX name.
Put the files in a pak, or directly in `assets/shapes` or `assets/images`.

| Asked for as   | Provide                                              | Becomes      |
|----------------|------------------------------------------------------|--------------|
| `MYICON.PNG` shape, such as `Cameo=` | `myicon_0000.png`, ..., or `myicon.png` | `ShapeSet` |
| `TITLE.PNG` picture                  | `title.png`                             | `BSurface` |

- Shape frames must be indexed PNGs of one size. Index 0 is transparent and the colors
  come from the game palette.
- Pictures may be indexed, RGB or RGBA.
- A picture's soft edges are the artist's choice. `"alpha": "keep"` (the default) blends
  them, and `"alpha": "discard"` makes each pixel solid or absent. `"alphaFiles"` sets
  one file apart. A pak says this in `otspak.json`, loose art in `assets/images/art.json`.
- Art is not stored in saves. Only its name is, and loading asks for it again through
  the same functions that reading the INI uses.
- A save records each mounted pak's name and version. Loading with a different set logs
  the differences and shows the first few in game. The save still loads. A pak edited
  without a new version is not noticed.
- The Art tab lists each built shape and held picture with its source and size, shows
  why a failed one failed, and totals the memory used. A shape previews as built.

## Markers

`[open N | held N | requests N | reads N]`. The Help button in the window explains them.

## String tables

A `.CSF` file previews as a table of its labels and their text, read by the same code the
game uses, so it shows what the game would get: the first value of each label, trimmed, up
to 2047 bytes. A label the file repeats shows its last entry. Search matches labels, text
and speech names. A line break shows as `\n`; hover over the text to see it laid out. An
unnamed mix entry that starts like a CSF shows as `#XXXXXXXX.CSF`.

The preview shows one file, not the merged result of every table the game loaded.

## Palettes

SHP and VXL previews default to Auto: cameo, mouse, animation, theater or unit palette,
following the current theater. It is a guess from the file name and animation types.
The list also offers every palette the game has loaded.

## Converters

The Converters tab lists every `ConvertClass` and `LightConvertClass` alive now: who owns
it, which globals or color schemes use it, its art palette and its table size. Open an entry
for details. **Copy list** puts the whole list on the clipboard.

## The Assets tab

The **Assets** tab shows the whole `assets` folder as a tree, with buttons to copy its path or
open it. Click a file to preview it, or open a mix to browse it. **(not read)** marks a file
in a folder the game does not look in. Press **Rescan** after adding or removing files.

## Tile sets, voxel motion and binary files

A tile set (`.TEM`, `.SNO` and so on) shows as the whole set or one sub-tile, with its extra
images or its depth. The extension picks the theater's tile palette.

A `.HVA` shows its sections and transforms, and plays on the `.VXL` of the same name if one
is found. Selecting that `.VXL` offers the same controls. `.BIN` files open as hex.

## Encrypted mixes

**ENCRYPTED** marks a mix whose directory is encrypted on disk, and any preview taken from
one. **In use** adds `[encrypted]` to the mix heading. Only the directory is encrypted, so
exported files are ordinary files. A mix inside an encrypted mix is marked only if its own
directory is encrypted.

## Export

**Export** above the preview saves the selected asset to `Exports/<archive>/<name>` in the
game folder. **Export all** inside an opened mix saves every entry of that mix. A name the
game does not know is saved as `#<CRC>` with a guessed extension. Existing files are
replaced.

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
- Previews cover text, palettes, SHP, PCX, PNG, TGA, JPEG, BMP, VXL, AUD, WAV, OGG, MP3, FLAC, CSF and hex.
  VXL previews have no HVA placement or lighting. VQA has no preview.
