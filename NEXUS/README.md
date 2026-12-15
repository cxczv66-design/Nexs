# NEXUS — PlayStation 3 Homebrew Ecosystem

NEXUS is a native Sony PlayStation 3 (PowerPC64 PPU) Homebrew application built in C and C++17 using **PSL1GHT** and the **PS3DEV** toolchain, targeting both **CFW** and **HEN** environments with live **English (LTR)** and **Arabic (RTL)** support.

## Milestone 02 Scope (Visual Engine & Core User Experience)

Building directly upon the audited Milestone 01.1 foundation, Milestone 02 delivers:

- **Visual Identity & Theme Engine (`source/theme/`, `source/ui/`)**: Deep black + electric blue + purple neon + PS5 glass aesthetic with 5 persistent presets (`NEXUS BLUE`, `CYBERPUNK PURPLE`, `PS5 DARK`, `NEON RED`, `CUSTOM THEME`), custom accent swatches, background styles, animation intensity, brightness control, and instant recovery reset.
- **Upgraded Graphics, Font & Image Pipeline (`source/graphics/`, `source/font/`, `source/image/`)**: Scissor clipping, rounded glass panels, ARGB texture blitting, throttled background particles, FreeType2 + `libpng` + `zlib` (`ps3libraries`) integration with bounded LRU caches and automatic bitmap/procedural fallbacks.
- **Home Dashboard (`modules/dashboard/`)**: Top status bar, 10-section Left Navigation rail, featured hero card, quick actions, live status cards, bottom controller hint bar, `Triangle` context menu, and honest *"In Development"* panels for Milestone 03/04 modules.
- **Game Library (`modules/game_library/`)**: Bounds-checked binary `PARAM.SFO` (`\x00PSF`) parser, incremental non-blocking HDD/USB folder & ISO scanner, duplicate merging, region inference, filter/search/sort, lazy-loaded `ICON0.PNG` + fallback covers, and persistent `library_cache.tsv` & `library_user.cfg`.
- **System Center (`modules/system_center/`)**: Safe read-only HDD free space, USB port detection, display telemetry, CFW/HEN confidence level, and honest sensor availability reporting.

## Directory Structure

```text
NEXUS/
├── README.md
├── LICENSE
├── Makefile
├── docs/
│   ├── ARCHITECTURE.md
│   ├── BUILD_AND_TEST.md
│   ├── COMPATIBILITY.md
│   └── DEPENDENCIES.md
├── source/
│   ├── main.cpp
│   ├── core/          (CoreEngine, ErrorLog, ConfigManager, Types)
│   ├── graphics/      (GraphicsEngine, FontAtlas)
│   ├── font/          (FontEngine - FreeType2 + bitmap fallback)
│   ├── image/         (ImageLoader + TextureCache LRU)
│   ├── theme/         (ThemeEngine - 5 presets + config persistence)
│   ├── ui/            (UiRenderer - icons, logo, particles, badges)
│   ├── navigation/    (PadInput, NavigationEngine)
│   ├── localization/  (LocalizationEngine, ArabicShaper, JsonReader)
│   ├── storage/       (StorageEngine - atomic writes & path checks)
│   ├── network/       (NetworkEngine contract - M3 HTTP/TLS)
│   └── compatibility/ (CompatibilityLayer - CFW/HEN guards)
├── modules/
│   ├── module_interface.hpp
│   ├── dashboard/     (Home Dashboard + 10-section shell)
│   ├── game_library/  (PARAM.SFO parser + incremental scanner)
│   ├── system_center/ (Read-only PS3 diagnostics)
│   └── ...            (Planned M3/M4 module scaffolds)
├── localization/
│   ├── en.json
│   └── ar.json
├── config/
│   └── nexus.default.cfg
├── tests/
│   └── test_main.cpp
└── build/
```

## Quick Start

### Building for PlayStation 3 (Requires PS3DEV + PSL1GHT)

```bash
export PS3DEV=/usr/local/ps3dev
export PSL1GHT=$PS3DEV
export PATH=$PATH:$PS3DEV/bin:$PS3DEV/ppu/bin:$PS3DEV/spu/bin

cd NEXUS
make        # Produces build/NEXUS.elf and build/NEXUS.self
make pkg    # Packages build/NEXUS.pkg for PS3 CFW/HEN installation
```

### Running Host Unit Tests (Requires g++ with C++17)

```bash
cd NEXUS
make test-host
```

See [docs/BUILD_AND_TEST.md](docs/BUILD_AND_TEST.md) and [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md) for detailed instructions and known Milestone 02 limitations.
