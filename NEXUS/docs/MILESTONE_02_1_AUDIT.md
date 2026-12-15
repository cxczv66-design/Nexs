# NEXUS — Milestone 02.1 Deep Code Audit & Hardening Report

## 1. Audit Scope & Rules Applied

This audit inspected 100% of the `/NEXUS/` native PlayStation 3 Homebrew C/C++17 codebase (`source/`, `modules/`, `tests/`, `localization/`, `assets/`, `config/`, and `Makefile`) prior to Milestone 03.

- **Preservation**: Existing Milestone 01, 01.1, and 02 systems were preserved and hardened in place rather than rewritten.
- **Verification Discipline**: Every code fix is backed by `-std=c++17 -O2 -Wall -Wextra -Werror -fno-exceptions -fno-rtti` host compilation and `134 / 134` deterministic unit tests in `tests/test_main.cpp`.
- **Native PS3 Toolchain Honesty**: `ps3dev`, `ppu-g++`, `PSL1GHT`, `rpcs3`, and real PS3 hardware are **not** installed in this container. Native PPU ELF/SELF/PKG compilation, FreeType2 runtime rasterization (`NEXUS_HAS_FREETYPE`), libpng runtime decoding (`NEXUS_HAS_LIBPNG`), and RSX/ioPad execution on hardware/emulator have **not** been executed here.

---

## 2. Verified Defects Discovered & Resolved

### [CRITICAL-01] `Makefile` Default Goal & PSL1GHT Build Rule Structural Errors
- **Affected Files**: `/NEXUS/Makefile`
- **Root Cause**:
  1. `test-host` was declared as the first Make target, causing `make` invoked with no arguments to compile/run host tests instead of building the PS3 `NEXUS.self` target.
  2. `ppu_rules` was included at top level without PSL1GHT's canonical recursive `$(BUILD)` directory switch (`ifneq ($(BUILD),$(notdir $(CURDIR)))`) and without exporting `CXXFILES`/`OFILES`/`OUTPUT` beforehand.
  3. `LD` was not explicitly bound to `$(CXX)`, risking C-linker (`ppu-gcc`) invocation instead of `ppu-g++`.
  4. `-lz` (`zlib`) was only appended when `libpng` was detected, omitting `-lz` when FreeType2 alone depended on zlib, and `pkg:` copied relative paths that break when evaluated inside `build/`.
- **Fix Applied**:
  - Set `.DEFAULT_GOAL := all`.
  - Implemented canonical recursive `$(BUILD)` sub-make dispatch exporting `TOPDIR`, `OUTPUT`, `DEPSDIR`, `VPATH`, `INCLUDE`, `CFILES`, `CXXFILES`, `SFILES`, and `OFILES` before `include $(PSL1GHT)/ppu_rules`.
  - Added `export LD := $(CXX)`.
  - Added `NEEDS_ZLIB := 1` for both FreeType2 and libpng detection blocks, linking `-lz` after `-lfreetype` and `-lpng16`/`-lpng`.
  - Updated `pkg:` copy paths to `$(TOPDIR)/...`.
- **Tests / Verification Proving Fix**:
  - Dry-run verification `make -C NEXUS -n PSL1GHT=/tmp/fake_psl1ght` confirms default `make` dispatches into `build/` (`all`) and attempts `include /tmp/fake_psl1ght/ppu_rules`.
  - `make -C NEXUS test-host` passes `134 / 134` checks cleanly.
- **Remaining Risks**: Actual `ppu-g++` compilation, `fself`/`pkg` execution, and `PORTLIBS_PPU` linking remain unverified until executed inside a `ps3dev` environment.

---

### [HIGH-01] `FontEngine` Glyph Cache Key Collisions, Zero-Height Glyph Re-rasterization & Handle Leak
- **Affected Files**: `/NEXUS/source/font/font_engine.hpp`, `/NEXUS/source/font/font_engine.cpp`
- **Root Cause**:
  1. Glyph cache lookups packed `(pxSize << 24) ^ codepoint` into a single `u32`, causing collisions across sizes and Arabic Presentation Forms-B / Latin codepoints.
  2. Space (`' '`) and other zero-bitmap-height glyphs were not explicitly marked valid, triggering repeated FreeType rasterization per frame.
  3. If `FT_Init_FreeType()` succeeded while neither TTF file existed, `m_ftLibrary` remained allocated until `shutdown()`.
  4. Missing upper bound on `pxSize`, missing bitmap dimension guard, and no handling for signed `slot->bitmap.pitch` strides (including negative pitch).
- **Fix Applied**:
  - Replaced packed hash keys with explicit `u32 codepoint`, `u16 pxSize`, and `bool valid` fields inside `CachedGlyph`.
  - Freed `FT_Library` immediately via `FT_Done_FreeType(lib)` when neither face loads in `init()`.
  - Clamped `pxSize` (`1..128`), guarded `slot->bitmap.width <= 256 && slot->bitmap.rows <= 256`, and copied rows using signed `slot->bitmap.pitch`.
- **Tests / Verification Proving Fix**:
  - Host test verifies `CachedGlyph` explicit key isolation between `' '` and `0xFEFC` at `22px`, plus fallback initialization with `cachedGlyphCount() == 0`.
- **Remaining Risks**: FreeType2 runtime rasterization (`#ifdef NEXUS_HAS_FREETYPE`) could not be executed in the host container because `freetype2` portlibs are absent here.

---

### [HIGH-02] `ImageLoader` PNG `IHDR` Length & `libpng` Row-Stride Overflow Validation
- **Affected Files**: `/NEXUS/source/image/image_loader.cpp`
- **Root Cause**:
  1. `inspectPngDimensions()` did not validate that the `IHDR` chunk length equals `13` bytes before reading width/height.
  2. In the `NEXUS_HAS_LIBPNG` path, `rgba(rowBytes * ph)` lacked explicit stride verification (`rowBytes == pw * 4u`) and overflow checks against `TextureCache::kMaxTotalBytes`.
- **Fix Applied**:
  - Enforced `ihdrLen == 13u` and `pixelCount <= kMaxImageWidth * kMaxImageHeight` / `pixelCount * 4ull <= TextureCache::kMaxTotalBytes`.
  - Validated `rowBytes == static_cast<std::size_t>(pw) * 4u` and `rowBytes <= TextureCache::kMaxTotalBytes / ph` before allocating RGBA buffers.
- **Tests / Verification Proving Fix**:
  - Host regression tests confirm `inspectPngDimensions()` rejects `IHDR` chunk length `!= 13`, `0x176` dimensions, and `> 1920x1080` PNG headers.
- **Remaining Risks**: Live `libpng` decompression of malformed compressed `IDAT` streams requires `NEXUS_HAS_LIBPNG` in `ps3libraries`.

---

### [HIGH-03] `ParamSfoParser` Overlapping Table Offsets & Data-Length Overflow
- **Affected Files**: `/NEXUS/modules/game_library/param_sfo.cpp`
- **Root Cause**:
  1. `keyTableStart` was not bounded against `indexEnd` (`20 + entryCount * 16`), allowing a forged `PARAM.SFO` key table to alias the index table.
  2. `dataTableStart` was not required to satisfy `dataTableStart >= keyTableStart`.
  3. Empty keys were not explicitly rejected, and entry data bounds needed overflow-safe subtraction (`dataLen <= size - absData`).
- **Fix Applied**:
  - Enforced `keyTableStart >= indexEnd`, `dataTableStart >= keyTableStart`, `absKey < dataTableStart`, non-empty `key`, and `dataLen <= dataMaxLen && dataLen <= size - absData`.
- **Tests / Verification Proving Fix**:
  - Added host regression tests constructing malformed `PARAM.SFO` buffers with `keyTableStart` overlapping the index table, `dataTableStart < keyTableStart`, and oversized `dataLen`, all returning `ErrorCode::ParseError`.

---

### [MEDIUM-01] `GameLibrary` Missing Scan Cancellation & Unsafe Enum Casts in Corrupted TSV Caches
- **Affected Files**: `/NEXUS/modules/game_library/game_library.hpp`, `/NEXUS/modules/game_library/game_library.cpp`
- **Root Cause**:
  1. Active incremental scans lacked a `cancelScan()` method to abort pending work cleanly.
  2. `loadCache()` and `loadUserPrefs()` cast parsed integers directly into `GameSource` and `GameRegion` enums without range bounds or strict digit parsing.
- **Fix Applied**:
  - Added `GameLibrary::cancelScan(ErrorLog* log)` to clear pending scan items, stop scanning, and restore user preferences.
  - Added `parseStrictU64` / `parseStrictU32` helpers and clamped `GameSource <= RemoteStore`, `GameRegion <= Unknown`, and `duplicateCount >= 1`.
- **Tests / Verification Proving Fix**:
  - Host regression tests prove `cancelScan()` halts an in-progress multi-frame scan cleanly and `loadCache()` clamps `source=999`, `region=250`, `sizeBytes="not_a_number"`, and `duplicateCount=0` safely.

---

### [MEDIUM-02] `ThemeEngine` & `ConfigManager` Corrupted Numeric Parsing, Background Desync & Recovery
- **Affected Files**: `/NEXUS/source/theme/theme_engine.hpp`, `/NEXUS/source/theme/theme_engine.cpp`, `/NEXUS/source/core/nexus_config.cpp`
- **Root Cause**:
  1. `std::atoi()` converted malformed non-numeric strings (e.g., `brightness_percent=corrupt`, `analog_deadzone=bad`) to `0`, silently clamping brightness to `50%` and deadzone to `8`.
  2. `ThemeEngine::parseFromString()` updated `m_config.backgroundStyle` without synchronizing `bgTop`/`bgBottom` colors.
  3. `setCustomColors()` preserved `a = 0` alpha, and `load()` accepted completely garbled files with zero valid keys as `Result::success()`.
- **Fix Applied**:
  - Added strict `parseStrictInt()` via `std::strtol` requiring full-token numeric parsing.
  - Extracted `ThemeEngine::applyBackgroundStyle()` and called it during `parseFromString()`.
  - Forced `a = 255` in `setCustomColors()`, required `validPairs > 0`, and reset to recovery defaults with `ErrorCode::ParseError` when zero valid pairs parse.
- **Tests / Verification Proving Fix**:
  - Host tests prove corrupt numeric values preserve defaults, `MidnightGrid` restores exact `bgTop`/`bgBottom` values across load, `setCustomColors` forces `a = 255`, and garbled `.cfg` files trigger `ErrorCode::ParseError` + safe recovery defaults.

---

### [MEDIUM-03] `CompatibilityLayer` & `SystemCenter` Provenance Honesty
- **Affected Files**: `/NEXUS/source/compatibility/compat_layer.hpp`, `/NEXUS/source/compatibility/compat_layer.cpp`, `/NEXUS/modules/system_center/system_center.hpp`, `/NEXUS/modules/system_center/system_center.cpp`
- **Root Cause**:
  1. Checking `/dev_flash/rebug`, `/dev_hdd0/boot_plugins.txt`, or `/dev_flash/sys/stage2.bin` previously set `CAP_TEMP_READ` and `cobraSyscallDetected = true` despite invoking zero LV2 syscalls.
  2. `SystemInfoSnapshot` lacked per-metric data provenance (`Measured` vs. `Heuristic` vs. `Unavailable` vs. `Simulated`).
- **Fix Applied**:
  - Removed `CAP_TEMP_READ` from filesystem heuristics and separated `cobraHeuristicDetected` from `cobraSyscallDetected`.
  - Added `DataOrigin` enum and provenance fields (`compatOrigin`, `hddOrigin`, `usbOrigin`, `displayOrigin`, `networkOrigin`, `tempOrigin`) to `SystemInfoSnapshot`.
  - Set `kAppVersion = "NEXUS v0.2.1 (M02.1 Audit)"` and calibrated PS3 confidence to `Medium` / `DataOrigin::Heuristic` unless syscall-verified.
- **Tests / Verification Proving Fix**:
  - Host tests verify `DataOrigin` provenance fields and ensure `cobraSyscallDetected == false`, `cobraHeuristicDetected == false`, and `!hasCapability(CAP_TEMP_READ)`.

---

### [MEDIUM-04] `DashboardModule` Unimplemented-Section Focus Trap & Unmapped Star Glyph
- **Affected Files**: `/NEXUS/modules/dashboard/dashboard_module.cpp`
- **Root Cause**:
  1. Navigating via `R1`/`L1` from `FocusZone::Content` onto an unimplemented section (e.g., `Store`, `Downloads`) left `m_focusZone == FocusZone::Content`, trapping focus.
  2. `renderLibrarySection()` appended `"  ★"` (`U+2605`) even though the 8x12 bitmap fallback lacks `U+2605`.
  3. Home Quick Actions and In-Development headers did not mirror icon/label coordinates in RTL mode.
- **Fix Applied**:
  - Forced `m_focusZone = FocusZone::Rail` in `setSection()` whenever `!isSectionImplemented(m_section)` (plus defensive fallback in `handleInput()`).
  - Replaced `"  ★"` with drawn `IconId::Star`.
  - Mirrored Home Quick Action and In-Dev icon/title X offsets under `rtl`.
- **Tests / Verification Proving Fix**:
  - Host regression test proves `R1` from `MyGames` (`FocusZone::Content`) into `Downloads` resets `focusZone()` to `FocusZone::Rail`, and full-screen `renderFrame()` exercises all active views without error.

---

### [LOW-01] `UiRenderer` Particle Guard, RTL Hint Alignment & `PadInput` Cleanup
- **Affected Files**: `/NEXUS/source/ui/ui_renderer.cpp`, `/NEXUS/source/navigation/pad_input.cpp`
- **Root Cause**: `UiRenderer::drawParticles()` divided/moduloed by display dimensions without checking `w == 0 || h == 0`, `drawButtonHint()` lacked RTL mirroring, and unused static constants shadowed dynamic repeat timing.
- **Fix Applied**: Guarded `w == 0 || h == 0` in `drawParticles()`, mirrored badge/label positions in `drawButtonHint()`, and verified warning-free `-Wall -Wextra -Werror` compilation.

---

## 3. Audit Verification Summary

- **Host C++17 Test Suite**: `134 / 134` assertions passed (`make -C NEXUS clean-host && make -C NEXUS test-host`).
- **Entrypoint Strict Syntax Check**: `NEXUS/source/main.cpp` passed `g++ -std=c++17 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -DNEXUS_HOST_BUILD -fsyntax-only`.
- **PS3 Native Target Status**: Verified `Makefile` sub-make dispatch (`make -C NEXUS -n PSL1GHT=/tmp/fake_psl1ght`); full PPU ELF/SELF/PKG build and hardware/emulator execution require an external `ps3dev`/`PSL1GHT` toolchain + RPCS3/PS3 console.
