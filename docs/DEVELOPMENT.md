# Jedi Import (Fallen Order + Survivor) – developer notes

## Layout

| Part | What it does |
|---|---|
| `src/js_io.*` | Survivor: IoStore containers (`.utoc/.ucas`, TOC version 2, directory index). Fallen Order: classic `.pak` v7 with patch paks. Oodle from the game folder |
| `src/js_zen.*` | Zen packages (UE 4.26) and legacy `.uasset/.uexp` packages (UE 4.21): names, imports/exports, tagged properties, bulk data |
| `src/js_mesh.*` | SkeletalMesh LOD0 (sections, vertex/skin buffers, bulk data), sockets |
| `src/js_anim.*` | AnimSequence: ACL 1.3 clips (vendor/acl), ACL 1.2 clips (vendor/acl12, Fallen Order) and the classic UE codecs |
| `src/js_figur.*` | Merges several meshes onto one skeleton (leader pose by bone name, socket attachments) |
| `src/js_bp.*` | Resolves character blueprints: components, customization pieces, SCS attach sockets, inheritance |
| `src/js_tex.*` | Material instances → textures (BC1–BC7 via bcdec, PNG via miniz), eye/hair helpers |
| `src/js_katalog.*` | Index of characters, meshes and animations, built in parallel and cached |
| `src/jsimport_*` | 3ds Max plugin (scene building, the two windows, MAXScript interface `JediCpp`) |
| `tools/jsdump.cpp` | Command line reader without the Max SDK |

## Format notes

### Game switch

Game 1 = Fallen Order, 2 = Survivor. `js::SpielImOrdner` detects the game from the folder (`global.utoc` → Survivor,
`pakchunk0-WindowsNoEditor.pak` → Fallen Order). The plugin keeps one loaded game per slot, one catalog cache
(`katalog.txt` / `katalog_fo.txt`) and one texture folder (`textures` / `textures_fo`) per game, because both games
name their assets `/Game/...`. Scene nodes carry `js_spiel`; the animation window loads the game of the selected character.

### Fallen Order (UE 4.21)

- `.pak` version 7, unencrypted index, Oodle blocks (compression flag 4, block offsets relative to the entry).
  Patch paks `*_<n>_P.pak` override the base paks.
- Legacy packages: `.uasset` summary + appended `.uexp`; bulk offsets are relative to `BulkDataStartOffset`.
- SkeletalMesh 4.21: no `ImportedMaterialSlotName` flag, no cooked-out LOD header, 4.21 skin weight buffer (4 or 8 influences).
- AnimSequence 4.21: ACL 1.2.1 clips (version 4, separate library `jsacl12` with a renamed namespace) and the classic
  ConstantKeyLerp / VariableKeyLerp / PerTrackCompression codecs (pre-4.23 scale track order).

### Survivor (UE 4.26)

- Containers are not encrypted; compression is Oodle (`oo2core_8_win64.dll` ships with the game and is loaded at runtime).
- Packages use **tagged** properties (`PKG_UnversionedProperties` is not set) – no mappings file is needed.
- Package ids: CityHash64 of the lower-case package name in UTF-16. Import hashes: path with `.`/`:` replaced by `/`.
- Package names ending in `_<number>` are stored as name stem plus FName number.
- SkeletalMesh deviations from stock 4.26: duplicated-vertex data is two plain arrays without element size;
  the static mesh vertex buffer carries an extra `bDropNormals` flag. `FPackedNormal` is signed int8.
- UE front faces are clockwise; after mirroring Y into 3ds Max the index order is kept.
- Animations: 16-byte raw-data GUID after the object GUID, then the compressed data header and an
  ACL 1.3 `CompressedClip` (tag `0xac10ac10`, version 5). 49 holster poses use `AnimCompress_BitwiseCompressOnly`.
- Additive clips (`src/js_misch.cpp`) are resolved onto their own reference pose (`RefPoseType`/`RefPoseSeq`/`RefFrameIndex`),
  in local or mesh space; the additive scale identity is 0. Saber stances over locomotion follow the game's
  `RsLayeredBlendDefinition` + `RsBoneMask` assets instead of covering the whole body.
- `TranslationRetargetingMode` of the clip's skeleton decides whether a bone length comes from the clip or from the character.
- Characters: `CharacterMesh0` + `DefaultCustomizationsAssets` (RsCustomizationPiece → `CustomizationRig`),
  other SkeletalMeshComponents, `SCS_Node.AttachToName` for weapons (a socket or a bone name).
  A head-slot customization replaces the `face` component.
  The Characters tab lists only complete figures (`PruefeTeile`: vertices weighted to the `head` subtree and
  to the rest, body at least 1/8 of the head; weapon/prop blueprints excluded) and imports them as one mesh
  (`VereineTeile`); the parts tabs keep single parts.
- Own clips (`EigeneClips`): clips under the character's `Characters/<Name>/` folder (plus closely related folders such as
  `Cere_AJK`) and cutscene clips named after its rig (`Hero_rig_090_…`). Keys are stored on the bones (`js_eigen`).
  A character without own clips falls back to the folders of its body parts.
- Materials: parameters are collected along the parent chain and scored by name; hair cards take their opacity
  from the ROD texture (`Opacity Channel`), eyes are rebuilt from the iris map and `Iris UV Radius`,
  BC7 normal maps get Z recomputed from X/Y.

## Tests

- `jsdump meshtest <list>`, `animtest <list>`, `figurtest` – every mesh, clip and character of the game;
  `jsdump -fo ...` runs the same commands on Fallen Order.
- `test\max_lauf.ps1 -Skript <script.ms>` runs a MAXScript test through a try/catch loader in its own minimized
  3ds Max 2027 instance (errors go to a log, never to a dialog).
- With `JSIMPORT_TESTFOTO=<file>` the windows render themselves into a PNG (PrintWindow) and close.

## Third-party code

ACL v1.3.5 and v1.2.1 (MIT), bcdec (MIT/Unlicense), miniz (MIT) – licenses in `vendor/`.

## Speed in 3ds Max

- Keys: `schnellkeys::KeyAnhang` sets the key count once; appending keys one by one gets slower with every key.
- Skin: Max measures the text width of all bone names after every added bone. `schnellkeys::SkinAnmelden` switches
  that off while the bones are registered and restores the setting afterwards.
- Measured in Max 2027: Cal (996 bones in the skin) 8.1 to 8.8 s before, now 3.0 to 3.6 s; mesh, weights and materials are
  identical.
