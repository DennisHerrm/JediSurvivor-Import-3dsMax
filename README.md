# Jedi Survivor Import for 3ds Max

Import characters and animations straight from **Star Wars Jedi: Survivor** into 3ds Max. No extraction tools, no FBX
round trip. The plugin reads the game's IoStore containers (`SwGame\Content\Paks\*.utoc/.ucas`) directly.

*Not affiliated with Lucasfilm, Disney, Respawn Entertainment, Electronic Arts or Autodesk. You need your own copy of the game.*

## Features

- **Complete characters**: 163 characters (Cal, Merrin, Cere, Bode, Greez, Vader, Inquisitors, troopers, creatures ...)
  are assembled exactly as the game builds them from its blueprints: body, head, hair, clothes, holsters and the
  weapon on its hand socket - one click, nothing to pick by hand.
- **Single parts**: every skeletal mesh in the game (1,948) in its own tabs. Ctrl+click several parts to combine them
  on one skeleton.
- Skeleton as Max bones, meshes with all UV channels and normals, Skin with up to 8 influences per vertex.
- Materials with base color, normal map and opacity (hair cards, lashes), decoded from the game textures (BC1–BC7)
  into PNG. Eyes are rebuilt like the game's eye shader (iris + sclera), hair colours from the melanin parameters.
- **Animation window**: every animation that fits the character's skeletons (body and facial clips), search,
  root motion on/off, **Load all to timeline** with a note track and `NeoDexSequenceData` sequence attributes.
- Animations are ACL-compressed in the game; they are decoded with the official ACL 1.3 library
  (39,517 of 39,518 clips readable).

## Requirements

- 3ds Max 2016 – 2027 (one plugin build per version; fully tested in 3ds Max 2026)
- Star Wars Jedi: Survivor installed (EA app / Steam / Epic). The game folder is found automatically.

## Usage

1. Menu **Jedi Survivor Tool → Import Jedi Survivor**. The first start builds an index (about 10–30 s).
2. Tab **Characters** → pick a character → **Import**. Only complete models are listed there (head, hair, body and weapons),
   imported as one mesh. To combine single parts yourself, use the parts tabs (**Cal parts**, **Character parts**, …).
3. **Animations…** → pick a clip → **Load**, or **Load all to timeline**. **Own clips** lists only the character's own
   animations (its folder and its cutscene clips); **Same skeleton** also shows clips of other characters sharing the skeleton.

MAXScript: `JediCpp.importBlueprint "" "Merrin" 3` (+8 = keep parts separate), `JediCpp.importCharacter "" "path1;path2" 3`, `JediCpp.applyAnimation "" path true`,
`JediCpp.loadAnimations "" "path1;path2" 10`, `JediCpp.showDialog()`, `JediCpp.showAnimDialog()`.

Files: settings, log and texture cache in `%LOCALAPPDATA%\JSImport`.

## Building

`BUILD.bat` builds every version whose SDK is installed, `BUILD.bat 2026` only one (Visual Studio 2022/2026 with CMake). `jsdump.exe` (no SDK needed):
`cmake -B build_tool -A x64` – a command line reader for checking the formats.

## Third-party code

- [ACL](https://github.com/nfrechette/acl) v1.3.5 – MIT
- [bcdec](https://github.com/iOrange/bcdec) – MIT / Unlicense
- [miniz](https://github.com/richgel999/miniz) – MIT

## License

GPL-3.0 with a linking exception for the 3ds Max SDK (see `LICENSE` and `LICENSE-EXCEPTION.md`).
