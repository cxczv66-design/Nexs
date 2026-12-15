# Build & Testing Guide (Milestone 04)

## 1. Prerequisites (PS3 Target Build)

1. Install **ps3toolchain** (`ps3dev` + `PSL1GHT`) and optional **ps3libraries** (`freetype2`, `libpng`, `zlib`, `curl`, `mbedtls` or `polarssl`) into `$PSL1GHT/portlibs/ppu`.
2. Export the standard environment variables in your shell:

```bash
export PS3DEV=/usr/local/ps3dev
export PSL1GHT=$PS3DEV
export PORTLIBS_PPU=$PSL1GHT/portlibs/ppu
export PATH=$PATH:$PS3DEV/bin:$PS3DEV/ppu/bin:$PS3DEV/spu/bin
```

3. Verify the toolchain binaries:

```bash
ppu-g++ --version
which make_self_npdrm pkg.py
```

## 2. Automated Cloud Build (GitHub Actions — Recommended for Mobile)

Push to `main` or a `v*` tag (or trigger **`NEXUS PS3 Release`** manually from the GitHub **Actions** tab) to run `.github/workflows/ps3-release.yml` on `ubuntu-22.04` with a prebuilt `PS3DEV` / `PSL1GHT` container:

1. Runs `make clean-host && make test-host` (`227` unit tests) and `python3 scripts/validate_pkg.py --self-test`.
2. Compiles `NEXUS.elf`, `NEXUS.self`, `USRDIR/EBOOT.BIN`, `PARAM.SFO`, and `NEXUS.pkg` via `make release`.
3. Validates every artifact with `python3 scripts/validate_pkg.py --dir release --strict --write-report` and `sha256sum -c SHA256SUMS.txt`.
4. Uploads **`NEXUS-PS3-RELEASE`** (containing `NEXUS.pkg`, `NEXUS.elf`, `NEXUS.self`, `SHA256SUMS.txt`, `BUILD_REPORT.md`, `USB_INSTALLATION_GUIDE.md`, and `ps3_build.log`), and publishes GitHub Releases automatically on `v*` tags.

See **`docs/MOBILE_BUILD_GUIDE.md`** for Android-phone instructions.

## 3. Compiling & Packaging Locally for PlayStation 3 (CFW + PS3HEN)

From inside `NEXUS/`:

```bash
# Run host verification, build build/NEXUS.elf + EBOOT.BIN, generate PARAM.SFO from config/sfo.xml,
# pack release/NEXUS.pkg, validate strict headers/checksums, and write release/BUILD_REPORT.md
./scripts/build_release.sh

# Validate generated artifacts directly:
python3 scripts/validate_pkg.py --dir release --strict --write-report

# Or invoke targets individually:
make              # build/NEXUS.elf & build/NEXUS.self
make pkg          # build/NEXUS.pkg
make release      # populate release/NEXUS.pkg, NEXUS.elf, NEXUS.self, ICON0.PNG, PARAM.SFO, SHA256SUMS.txt
make clean        # clean PS3 build artifacts
```

### Runtime Asset Layout Inside `NEXUS.pkg`

- `ICON0.PNG` (320x176 XMB game icon)
- `PARAM.SFO` (`TITLE=NEXUS`, `TITLE_ID=NEXUS0001`, `CATEGORY=HG`, generated from `config/sfo.xml`)
- `USRDIR/EBOOT.BIN`
- `USRDIR/localization/en.json` and `ar.json`
- `USRDIR/config/nexus.default.cfg`
- `USRDIR/assets/catalog/demo_store.json` and `free_play_demo.json`
- `USRDIR/assets/fonts/*.ttf` (optional; bitmap font fallback runs if absent)
- `USRDIR/assets/covers/`

## 3. Testing on Emulator (RPCS3) & Real PS3 Hardware (CFW / HEN)

See **`docs/USB_INSTALLATION_GUIDE.md`** for full FAT32 MBR USB preparation, CFW vs PS3HEN installation steps, PKG Center staging workflow, and error code troubleshooting.

### Milestone 04 Verification Checklist

1. **System Center**: Confirm multi-signal runtime detection (`PS3 HEN`, `CFW (Cobra)`, `CFW (Standard)`, or `Unknown`) and the 8-item 6-state capability matrix.
2. **PKG Center (`Browser` / `Details` / `History`)**:
   - Scan USB (`/dev_usb000`–`007`) and `/dev_hdd0/packages`.
   - Cycle filters (`[L2]`: All / USB / HDD0 / Valid / Issues) and sort (`[R2]`), view install history (`[Start]`).
   - Open Package Details (`[X]`), verify `Signature: NOT verified`, run streaming SHA-256 (`[R2]`), stage to `/dev_hdd0/packages/` (`[X] -> Confirm`), and confirm direct install (`[L2]`) reports honest `Not Implemented` without faking execution.
   - Verify `[Square]` switches live to Arabic RTL across all PKG Center views & modals.

## 4. Host Unit Tests & Strict Entrypoint Check (No PS3 Toolchain Required)

All platform-independent C++17 logic (Milestones 01–04, including multi-signal `CompatibilityLayer`, `PkgParser`, `release/PARAM.SFO`, `PkgCenterModule` staging/guards/history, and `CoreEngine` DualShock 3 flows) compiles natively on Linux/macOS:

```bash
cd NEXUS
make clean-host && make test-host
```

This builds `build/nexus_host_tests` with `-std=c++17 -O2 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -DNEXUS_HOST_BUILD` and `-pthread`, executing **`227` deterministic unit tests**. Verify the PS3 entrypoint separately:

```bash
g++ -std=c++17 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -DNEXUS_HOST_BUILD -Isource -Imodules -fsyntax-only source/main.cpp
```
