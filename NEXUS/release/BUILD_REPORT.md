# NEXUS Milestone 04 — Native PS3 Release & Verification Report

**Application**: `NEXUS` (`NEXUS0001`, Category `HG`, Content ID `UP0001-NEXUS0001_00-0000000000000001`)  
**Target Environments**: PlayStation 3 CFW (Cobra & Standard) + PS3HEN (HFW)

---

## 1. Real Build Environment Probe Results

Commands executed inside this Linux `x86_64` container:

- `which ppu-gcc ppu-g++ make_self_npdrm pkg.py`: **none found** (exit non-zero).
- `env | grep -iE 'ps3|psl1ght'`: **empty** (`$PS3DEV` and `$PSL1GHT` are not installed; `/usr/local/ps3dev` does not exist).
- `which python3 sha256sum g++ make`: available on host (`/usr/bin/python3`, `/usr/bin/sha256sum`, `g++`, `make`).

### Native PS3 Packaging Status (`NEXUS.pkg`)

- **`NEXUS.pkg`**: **NOT GENERATED in this container** because the Sony PS3 `ps3dev` / `PSL1GHT` PPU cross-compiler (`ppu-g++`), NPDRM SELF tool (`make_self_npdrm`), and PKG packer (`pkg.py`) are absent.
- **`NEXUS.elf` / `NEXUS.self`**: **NOT GENERATED in this container** (same PPU toolchain blocker).
- **Zero Fake Artifacts**: No dummy, empty, renamed-ZIP, or web-wrapped `.pkg` / `.elf` / `.self` binary was created.
- **Generated & Verified Release Assets (`NEXUS/release/`)**:
  - `ICON0.PNG` (`2,460` bytes — SHA-256: `419ba5028d7301edba4cacf51c13f97694c3e913e94aa6aaf967b28f9c53821f`)
  - `PARAM.SFO` (`1,040` bytes, generated directly from `config/sfo.xml` and verified by `nexus::ParamSfoParser` in unit tests — SHA-256: `a75d2088452543b89b4cb506806f8954c4ab5879d0e5a72bc2f93e651d138c49`)
  - `SHA256SUMS.txt` (real SHA-256 checksums for all generated artifacts)
  - `USB_INSTALLATION_GUIDE.md` (CFW & PS3HEN installation instructions)

---

## 2. Host C++17 Verification Results (Actually Executed)

1. `make -C NEXUS clean-host && make -C NEXUS test-host`
   - Flags: `-std=c++17 -O2 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -DNEXUS_HOST_BUILD -pthread`
   - Result: **`227 / 227` PASS, `0` FAIL** (includes Milestones 01, 01.1, 02, 02.1, 03, and 04 PKG Center + Multi-Signal CFW/HEN + `release/PARAM.SFO` tests).
2. `g++ -std=c++17 -O2 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -DNEXUS_HOST_BUILD -INEXUS/source -INEXUS/modules -fsyntax-only NEXUS/source/main.cpp`
   - Result: **PASS** (zero warnings or errors).

---

## 3. Producing the Installable `NEXUS.pkg` on a `ps3dev` Machine

Run the release pipeline script inside any Linux/WSL/macOS environment with `ps3toolchain` + `PSL1GHT` installed:

```bash
export PS3DEV=/usr/local/ps3dev
export PSL1GHT=$PS3DEV
export PORTLIBS_PPU=$PSL1GHT/portlibs/ppu
export PATH=$PATH:$PS3DEV/bin:$PS3DEV/ppu/bin:$PS3DEV/spu/bin

cd NEXUS
./scripts/build_release.sh
```

That invokes `make release`, which compiles `build/NEXUS.elf`, creates `build/NEXUS.self` / `USRDIR/EBOOT.BIN` via `make_self_npdrm`, generates `PARAM.SFO` from `config/sfo.xml`, packs `release/NEXUS.pkg` via `pkg.py` (`CONTENTID=UP0001-NEXUS0001_00-0000000000000001`), copies `ICON0.PNG` & `PARAM.SFO`, and writes updated `release/SHA256SUMS.txt`.
