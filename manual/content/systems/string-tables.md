---
title: String tables
summary: "CSF string tables translate names, briefings and the game's own text."
category: interface-controls
keys:
  - UIName
---

## Files

The game reads these CSF files at startup, loose or from a mixfile, in this order. A later file replaces the labels it repeats and adds new ones. All of them are optional.

| File | Language it must be in |
| --- | --- |
| `TIBSUN.CSF` | Any. It sets the language of the files below. |
| `OPENTS.CSF` | Any. |
| `OPENTS_x.CSF` | The language set so far. |
| `STRINGTABLE00.CSF` to `STRINGTABLE99.CSF` | The language set so far. |

`x` is the language letter: `e` English, `g` German, `f` French, `s` Spanish, `i` Italian, `j` Japanese, `k` Korean, `c` Chinese. A file marked for every language is taken in any case. The last two rows need CSF version 2 or later. Without `TIBSUN.CSF`, the language is English until a `STRINGTABLE` file names one.

A damaged file is skipped whole.

## Labels

Labels match without regard to case. Only the first value of a label is used, and text longer than 2047 bytes is cut.

A label named after a `TXT_` identifier, such as `TXT_OK`, replaces that `Language.dll` string. Keep the same `%` placeholders in the same order as the original text, or the game can crash.

## Names and briefings

[`UIName`](/keys/uiname/) names an object type, or a mission in its `MISSION.INI` section. A mission's `Briefing` can be a label; a value that no table holds names a text section, as before.
