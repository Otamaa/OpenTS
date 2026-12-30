---
title: Translate text with CSF string tables
category: feature
release: 0.3.0
targets:
- type: system
  id: string-tables
  effect: added
- type: key
  id: UIName
  effect: added
credit: [gibbo101, Otamaa]
---

CSF string tables can replace `Language.dll` strings, name object types and missions through `UIName=`, and hold mission briefings. The file format and load order follow ra2-decomp and Phobos.

Saves made before this change do not load.
