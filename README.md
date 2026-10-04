# Jedi Survivor Import for 3ds Max

Import characters and animations straight from **Star Wars Jedi: Survivor** into 3ds Max. No extraction tools, no FBX
round trip. The plugin reads the game's IoStore containers (`SwGame\Content\Paks\*.utoc/.ucas`) directly.

*Not affiliated with Lucasfilm, Disney, Respawn Entertainment, Electronic Arts or Autodesk. You need your own copy of the game.*

## Features

- **Character window**: every skeletal mesh in the game (1,948), sorted into Cal / Characters / Weapons + items / World.
- **Combine parts**: Ctrl+click body, head and hair (for example `Hero_rig` + `hero_rig_face` + `hero_rig_hair`) and
  import them as **one character on one skeleton**. Head and hair are moved onto the body exactly as the game does it.
- Skeleton as Max bones, meshes with all UV channels and normals, Skin with up to 8 influences per vertex.
- Materials with base color and normal map, decoded from the game textures (BC1–BC7) into PNG.
- **Animation window**: every animation that fits the character's skeletons (body and facial clips), search,
  root motion on/off, **Load all to timeline** with a note track and `NeoDexSequenceData` sequence attributes.
- Animations are ACL-compressed in the game; they are decoded with the official ACL 1.3 library.

## Requirements

- 3ds Max 2026 (version 0.1.0 is built and tested for 2026 only)
- Star Wars Jedi: Survivor installed (EA app / Steam / Epic). The game folder is found automatically.

## Usage

1. Menu **Jedi Survivor Tool → Import Jedi Survivor**. The first start builds an index (about 10–30 s).
2. Pick a mesh (or several with Ctrl+click) → **Import**.
3. **Animations…** → pick a clip → **Load**, or **Load all to timeline**.

MAXScript: `JediCpp.importCharacter "" "path1;path2"`, `JediCpp.applyAnimation "" path true`,
`JediCpp.loadAnimations "" "path1;path2" 10`, `JediCpp.showDialog()`, `JediCpp.showAnimDialog()`.

Files: settings, log and texture cache in `%LOCALAPPDATA%\JSImport`.

## Building

`BUILD.bat 2026` (Visual Studio 2022/2026 with CMake, 3ds Max 2026 SDK). `jsdump.exe` (no SDK needed):
`cmake -B build_tool -A x64` – a command line reader for checking the formats.

## Third-party code

- [ACL](https://github.com/nfrechette/acl) v1.3.5 – MIT
- [bcdec](https://github.com/iOrange/bcdec) – MIT / Unlicense
- [miniz](https://github.com/richgel999/miniz) – MIT

## License

GPL-3.0 with a linking exception for the 3ds Max SDK (see `LICENSE` and `LICENSE-EXCEPTION.md`).
