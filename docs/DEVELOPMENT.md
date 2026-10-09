# Jedi Survivor Import – developer notes

## Layout

| Part | What it does |
|---|---|
| `src/js_io.*` | IoStore containers (`.utoc/.ucas`, TOC version 2, directory index), Oodle from the game folder |
| `src/js_zen.*` | Zen packages (UE 4.26): name batch, export/import maps, script objects, tagged properties |
| `src/js_mesh.*` | SkeletalMesh LOD0 (sections, vertex/skin buffers, bulk data), sockets |
| `src/js_anim.*` | AnimSequence: ACL 1.3 clips (vendor/acl) and the legacy UE bitwise codec |
| `src/js_figur.*` | Merges several meshes onto one skeleton (leader pose by bone name, socket attachments) |
| `src/js_bp.*` | Resolves character blueprints: components, customization pieces, SCS attach sockets, inheritance |
| `src/js_tex.*` | Material instances → textures (BC1–BC7 via bcdec, PNG via miniz), eye/hair helpers |
| `src/js_katalog.*` | Index of characters, meshes and animations, built in parallel and cached |
| `src/jsimport_*` | 3ds Max plugin (scene building, the two windows, MAXScript interface `JediCpp`) |
| `tools/jsdump.cpp` | Command line reader without the Max SDK |

## Format notes

- Containers are not encrypted; compression is Oodle (`oo2core_8_win64.dll` ships with the game and is loaded at runtime).
- Packages use **tagged** properties (`PKG_UnversionedProperties` is not set) – no mappings file is needed.
- Package ids: CityHash64 of the lower-case package name in UTF-16. Import hashes: path with `.`/`:` replaced by `/`.
- Package names ending in `_<number>` are stored as name stem plus FName number.
- SkeletalMesh deviations from stock 4.26: duplicated-vertex data is two plain arrays without element size;
  the static mesh vertex buffer carries an extra `bDropNormals` flag. `FPackedNormal` is signed int8.
- UE front faces are clockwise; after mirroring Y into 3ds Max the index order is kept.
- Animations: 16-byte raw-data GUID after the object GUID, then the compressed data header and an
  ACL 1.3 `CompressedClip` (tag `0xac10ac10`, version 5). 49 holster poses use `AnimCompress_BitwiseCompressOnly`.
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

- `jsdump meshtest <list>`, `animtest <list>`, `figurtest` – every mesh, clip and character of the game.
- `test\maxlauf.ps1 <script.ms>` builds, installs and runs a MAXScript test in its own 3ds Max 2026 instance.
- With `JSIMPORT_TESTFOTO=<file>` the windows render themselves into a PNG (PrintWindow) and close.

## Third-party code

ACL v1.3.5 (MIT), bcdec (MIT/Unlicense), miniz (MIT) – licenses in `vendor/`.
