# Jedi Import for 3ds Max – Fallen Order + Survivor

Import characters and animations straight from **Star Wars Jedi: Fallen Order** and **Star Wars Jedi: Survivor** into
3ds Max. No extraction tools, no FBX round trip. The plugin reads the game files directly: Survivor's IoStore containers
(`SwGame\Content\Paks\*.utoc/.ucas`) and Fallen Order's `.pak` files. Switch between the two games at the top of the
window, like the TFU 1 / TFU 2 switch of the TFU importer.

*Not affiliated with Lucasfilm, Disney, Respawn Entertainment, Electronic Arts or Autodesk. You need your own copy of the game.*

## Features

- **Two games, one window**: buttons **Fallen Order** / **Survivor** at the top. Each game keeps its own game folder,
  index and texture cache; both can be in the same scene.
- **Complete characters**: Survivor 171, Fallen Order 118 (Cal, Merrin, Cere, Greez, Vader, Inquisitors, troopers,
  creatures ...) are assembled exactly as the game builds them from its blueprints: body, head, hair, clothes, holsters
  and the weapon on its hand socket - one click, nothing to pick by hand.
- **Single parts**: every skeletal mesh of the game (Survivor 1,948, Fallen Order 701) in its own tabs. Ctrl+click
  several parts to combine them on one skeleton.
- Skeleton as Max bones, meshes with all UV channels and normals, Skin with up to 8 influences per vertex.
- Materials with base color, normal map and opacity (hair cards, lashes), decoded from the game textures (BC1–BC7)
  into PNG. Eyes are rebuilt like the game's eye shader (iris + sclera), hair colours from the melanin parameters.
- **Animation window**: every animation that fits the character's skeletons (body and facial clips), search,
  root motion on/off, **Load all to timeline** with a note track and `NeoDexSequenceData` sequence attributes.
- Animations are decoded with the official ACL library (Survivor: ACL 1.3, 39,517 of 39,518 clips; Fallen Order:
  ACL 1.2 plus the classic Unreal codecs, all 21,476 clips). The animation window always uses the game of the
  selected character.

## Requirements

- 3ds Max 2016 – 2027 (one plugin build per version; tested in 3ds Max 2027, Survivor also in 2026)
- Star Wars Jedi: Fallen Order and/or Star Wars Jedi: Survivor installed (EA app / Steam / Epic). The game folders are
  found automatically.

## Usage

1. Menu **Jedi Tool → Import Jedi**. Pick **Fallen Order** or **Survivor** at the top. The first start of each game
   builds an index (about 10–30 s).
2. Tab **Characters** → pick a character → **Import**. Only complete models are listed there (head, hair, body and weapons),
   imported as one mesh. To combine single parts yourself, use the parts tabs (**Cal parts**, **Character parts**, …).
   In Survivor, Cal comes as **Cal** (default look) plus 24 ready-made outfits (**Cal_Wanderer**, **Cal_Hunter**, **Cal_Inquisitor**,
   **Cal_JFO** …), assembled from the game's customization pieces like the in-game wardrobe (each jacket picks the matching
   shirt/pants variant). In Fallen Order, Cal comes in his default look.
3. **Animations…** → pick a clip → **Load**, or **Load all to timeline**. **Own clips** lists only the character's own
   animations (its folder and its cutscene clips); **Same skeleton** also shows clips of other characters sharing the skeleton.
   Facial and cutscene clips are hidden until you switch on **Face** / **Cutscenes**. Tip: search `nav_run_f` for Cal's run cycle.
   **Show → Favorites** lists starred clips; **★ Favorite** stars/unstars the selected clip (one list per game). Preset for Cal: walk/run/sprint
   loops with and without lightsaber (the saber stance is blended over the cycle with the game's own bone masks), plus clips marked "JKA" for Jedi Academy's
   humanoid set (Force dash, wall run, saber attacks) – 72 in Survivor, the 38 of them that also exist in Fallen Order.
   MAXScript: `"base.uasset|overlay_ADD.uasset"` applies a clip with an additive overlay.
   Clips marked **(additive)** store only a difference; the importer puts them on the reference pose the game made them for.

MAXScript: `JediCpp.importBlueprint "" "Merrin" 3` (+8 = keep parts separate), `JediCpp.importCharacter "" "path1;path2" 3`, `JediCpp.applyAnimation "" path true`,
`JediCpp.loadAnimations "" "path1;path2" 10`, `JediCpp.showDialog()`, `JediCpp.showAnimDialog()`. The first argument is the game folder:
empty = the game selected in the window, or pass a folder to choose the game, e.g.
`JediCpp.importBlueprint @"C:\Program Files\EA Games\Jedi Fallen Order" "Cal" 1`.

Files: settings, log, indexes and texture caches in `%LOCALAPPDATA%\JSImport` (`katalog.txt`/`textures` for Survivor,
`katalog_fo.txt`/`textures_fo` for Fallen Order).

Up to 0.1.0 the menu was called **Jedi Survivor Tool**; it is renamed to **Jedi Tool** on the next start.

## Building

`BUILD.bat` builds every version whose SDK is installed, `BUILD.bat 2027` only one (Visual Studio 2022/2026 with CMake). `jsdump.exe` (no SDK needed):
`cmake -B build_tool -A x64` – a command line reader for checking the formats.

## Third-party code

- [ACL](https://github.com/nfrechette/acl) v1.3.5 and v1.2.1 – MIT
- [bcdec](https://github.com/iOrange/bcdec) – MIT / Unlicense
- [miniz](https://github.com/richgel999/miniz) – MIT

## License

GPL-3.0 with a linking exception for the 3ds Max SDK (see `LICENSE` and `LICENSE-EXCEPTION.md`).
