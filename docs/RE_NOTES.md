# Kenshi Reverse-Engineering Notes (`RE_NOTES.md`)

> Cross-tool & cross-session index of verified reverse-engineering facts for Kenshi.

## Target Baseline
- **Executable**: `<Kenshi>\kenshi_x64.exe`
- **Version**: `1.0.68 - x64 (Newland)` (`currentVersion.txt`)
- **File size**: `36,718,592` bytes
- **SHA256 prefix**: `a596ab4e407c67b5`
- **ImageBase**: `0x140000000`
- **SizeOfImage**: `0x232d000`
- **Key Sections**:
  - `.text`: VA `0x1000`, VSize `0x1671412`, Raw `0x400`, RSize `0x1671600`
  - `.rdata`: VA `0x1673000`, VSize `0x54a4cb`, Raw `0x1671a00`, RSize `0x54a600`
  - `.data`: VA `0x1bbe000`, VSize `0x58e000`, Raw `0x1bbc000`, RSize `0x569c00`
  - `.pdata`: VA `0x214c000`, VSize `0xf1e6c`, Raw `0x2125c00`, RSize `0xf2000`

---

## Core Functions & Call Graph

### `AppearanceHuman::calculateStatsAppearance(AppearanceHuman* this)`
- **Address**: VA `0x14052bc70` (RVA `0x52bc70`), end `0x14052be78` (size `0x209`)
- **Thunk**: VA `0x140014a42` (`E9 29 72 51 00`)
- **Calling Convention**: x64 `__fastcall` (`rcx = AppearanceHuman* this`), returns `void`
- **Unique AOB Signature (30 bytes, 1 match in `.text`)**:
  ```
  40 53 48 83 EC 60 48 83 B9 D8 00 00 00 00 48 8B D9 0F 84 ?? ?? ?? ?? 48 8B 81 F0 00 00 00
  ```
- **Prologue (first 14 bytes, fully position-independent — safe for 14-byte `FF 25` detour)**:
  ```
  40 53                    push rbx
  48 83 EC 60              sub  rsp, 0x60
  48 83 B9 D8 00 00 00 00  cmp  qword ptr [rcx + 0xd8], 0
  ```
- **Callers** (only 2 in the entire executable, both via thunk `0x140014a42`):
  1. `0x1405318b7` inside `updateDynamicAppearance` (`0x140531820..0x140531cb2`, references `muscleBlend`)
  2. `0x140533923` inside `AppearanceHuman::vtable[6]` (`0x1405338f0..0x140533b42`, initial appearance setup)
- **Exact Vanilla Formula**:
  - `strengthEffective = CharStats->vtable[2]()` (`+0x10`, reads `[stats+0x80]*[stats+0x34]`, or `[stats+0x88]*[stats+0x34]` for muscleDef)
  - `bulkRaw = max(strEffective, [stats+0xd4], [stats+0xd0]) * 0.01f` (weapon/armour smithing + strength)
  - `bulk = (bulkRaw - 0.2f) / (0.99f - 0.2f)` — **NO CLAMP**. At Strength 0 -> `-0.253`, Strength 20 -> `0.0`, Strength 99 -> `1.0`, Strength 500 -> `+6.076`.
  - `muscleDef = clamp((muscleRaw - 0.2f) / (maxBound - 0.2f), 0.0f, 1.0f)` where `maxBound = isFemale ? 0.99f : 0.90f`
  - `skinny = clamp((1.0f - clamp(hunger - 1.0f, 0.0f, 1.0f)) * 1.5f, 0.0f, 1.0f)`

### `AppearanceHuman::applyBodyScale` (bone scaling consumer)
- **Address**: VA `0x14052e6c0` (RVA `0x52e6c0..0x530715`, size `8277`), thunk `0x140015de8`
- **Behavior**: Linearly interpolates (`lerp(1.0f, targetScale, bulk)`) using `this+0x1a0` (`bulk`) across bone scale targets (`1.27`, `1.13`, `1.12`, etc.) without clamping `bulk`. At `bulk = 6.076` (Strength 500), `1.0 + 0.27 * 6.076 = 2.64x` bone bloat.

### `AppearanceHuman::updateDynamicAppearance`
- **Address**: VA `0x140531820..0x140531cb2`
- **Behavior**: Checks dirty state (`+0x194`, `+0x198`, `+0x19c`), calls `calculateStatsAppearance` (`0x140014a42`), updates `muscleBlend` shader parameter on material based on `+0x1a4` (`muscleDef`) and `+0x1a8` (`skinny`), calls `applyBodyScale` (`0x140015de8`), and refreshes cached stat snapshots.

---

## Key Struct Offsets

### `AppearanceHuman`
| Offset | Type | Semantics |
| :--- | :--- | :--- |
| `+0xd8` | `Ogre::Entity*` | Mesh entity pointer (early-return guard if `nullptr`) |
| `+0xf0` | `CharacterHuman*` | Owning character (`+0x450` = `CharStats*`, `+0x4b8` = `float hunger`) |
| `+0x140` | `uint8_t` | Gender flag (`0` = male, non-zero/`1` = female) |
| `+0x194..+0x19c` | `float/float/int` | Cached stat dirty-check snapshot |
| `+0x1a0` | `float` | `bulk` (physical volume scaling — **unclamped in vanilla**) |
| `+0x1a4` | `float` | `muscleDef` (normal map blend `[0, 1]`, clamped in vanilla) |
| `+0x1a8` | `float` | `skinny` (thinness morph `[0, 1]`, clamped in vanilla) |

### VTables (RVA)
- `AppearanceBase`: `0x16e6038` (14 entries)
- `AppearanceHuman`: `0x16e6338` (14 entries; `[6]`=`0x5338f0`, `[12]`=`0x531430`)
- `AppearanceAnimal`: `0x16e6598` (14 entries)
- `CharStats`: `0x1724288` (6 entries; `[2]`=`0x641480`)

---

## Plugin Entry Points & Gotchas
1. **Standalone Ogre3D Plugin (`Plugins_x64.cfg`)**:
   - Export `extern "C" void dllStartPlugin()` and `extern "C" void dllStopPlugin()`.
   - Zero prerequisites; works natively on Kenshi `1.0.68` and `1.0.65`.
2. **`RE_Kenshi` Workshop Auto-Load**:
   - Must export MSVC-mangled `?startPlugin@@YAXXZ` (**NOT** plain `startPlugin`).
   - Pair with a minimal `.mod` inside `mods\<ModName>\`.
3. **Gotchas**:
   - Do **not** perform heavy work or hooking inside `DllMain`; only store `HMODULE` and call `DisableThreadLibraryCalls`.
   - `clang++` on MSYS2 `clang64` links `libc++`/`libunwind` if C++ runtime features are used; compile with pure Win32/C headers and `-fno-exceptions -fno-rtti` and verify via `llvm-objdump -p`.
   - `bulk` (`+0x1a0`) can be legitimately negative (below Strength ~20). Never multiply negative values by `FemaleBulkScale` or clamp them up to `0`.

---

## `AppearanceHuman::applyBodyScale` Bone-by-Bone Breakdown (`0x14052e6c0`)
- **`Arm bulk` & `Legs bulk`**: `lerp(bulk, 1.0f, 1.27f)` male / `1.24f` female (`[rbp-0x80]`)
- **`Chest`, `Shoulders`, `Neck`**: `lerp(bulk, 1.0f, 1.13f)` male / `1.12f` female (`[rsp+0x68]`)
- **`Waist`, `Stomach`, `Pelvis`, `Head`, `Hands`**: `1.00f` (NOT scaled by `bulk`)
- **Design takeaway**: `bulk = 0.92` (`1.248x` arms vs `1.000x` waist) still produces exaggerated Popeye-like shoulders/arms; `bulk <= 0.50` (`<= 1.135x` arms, `<= 1.065x` chest/shoulders) reads as naturally athletic human proportions.

---

## `OIS64.dll` Keyboard Cooperative Level (`DISCL_NOWINKEY`)
- **Binary**: `OIS64.dll` (`ImageBase = 0x180000000`, statically imported by `kenshi_x64.exe`)
- **Cause of blocked `Win + Space` / IME switching**: `kenshi_x64.exe` passes `w32_mouse` only (never `w32_keyboard`). `OIS64.dll` falls back to default `kbSettings = 0x16` (`DISCL_NONEXCLUSIVE | DISCL_FOREGROUND | DISCL_NOWINKEY`), which blocks the Windows key in-game even in Borderless mode.
- **Target Instruction**: VA `0x18000b5f3` (RVA `0xb5f3`), `mov edx, 0x16` at offset `+7` of pattern.
- **Unique AOB Signature (23 bytes, 1 match in `OIS64.dll` `.text`)**:
  ```
  8B 81 E0 00 00 00 BA 16 00 00 00 83 F8 00 0F 44 C2 89 81 E0 00 00 00
  ```
- **In-memory patch**: change immediate byte at `match + 7` from `0x16` to `0x06` (strips `DISCL_NOWINKEY`, keeps `DISCL_NONEXCLUSIVE | DISCL_FOREGROUND`).
- **Timing**: Ogre loads `Plugins_x64.cfg` DLLs BEFORE OIS initializes (`kenshi.log`: `07:42:45` vs `07:42:55+`), and `OIS64.dll` is already mapped via static import table.
