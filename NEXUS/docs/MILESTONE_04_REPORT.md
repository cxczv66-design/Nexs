# NEXUS — Milestone 04 Engineering Report

**Milestone**: 04 — Native PKG Center + Installation Manager + Dual CFW/HEN Support + Release Pipeline  
**Status**: Complete on Host C++17 Verification (`227 / 227` PASS); `PARAM.SFO` (`1,040` bytes), `ICON0.PNG`, `config/sfo.xml`, `scripts/build_release.sh`, and release/installation guides generated and verified. Native `NEXUS.elf`, `NEXUS.self`, and `NEXUS.pkg` require `ps3dev`/`PSL1GHT` (`ppu-g++`, `make_self_npdrm`, `pkg.py`), which is not installed in this Linux x86_64 container.

---

## 1. Summary of Implemented Systems

1. **Multi-Signal CFW & PS3HEN Compatibility Layer (`source/compatibility/compat_layer.*`, `modules/system_center/*`)**
   - Added `RuntimeEnvironment` (`Unknown`, `CfwCobra`, `CfwStandard`, `Hen`, `HostSimulation`, `DetectionUnavailable`) and `EnvironmentProbeSignals` probing multiple non-destructive markers (`/dev_hdd0/hen/PS3HEN.BIN`, `/dev_flash/vsh/module/hen_plugin.sprx`, `hen_enable.xml`, `stage2.bin`, `/dev_flash/rebug`, `boot_plugins.txt`) instead of trusting a single file or calling unverified LV2 syscalls.
   - Conflicting HEN+CFW markers or single uncorroborated HEN markers fall back honestly to `Unknown`; inaccessible roots report `DetectionUnavailable`.
   - Implemented the 8-feature, 6-state `FeatureAvailability` matrix (`Supported`, `Unsupported`, `RequiresHenActivation`, `RequiresCfw`, `RequiresAdditionalDependency`, `Unknown`), rendered live inside **System Center**.

2. **Bounded PS3 PKG Structural Parser (`modules/pkg_center/pkg_parser.*`)**
   - Big-endian `\x7FPKG` header parser capped at `64 KiB` header read and `<= 64` metadata records (`0x01` DRM, `0x02` content type, `0x04`/`0x0E` version).
   - Validates 192-byte minimum size, magic, `declaredTotalSize == actualFileSize` (detecting truncated and oversized files), metadata bounds, and `<= 16 GiB` safety ceiling (plus 4 GiB FAT32 warning threshold).
   - Extracts `titleId` strictly from valid header Content IDs (never from filenames), streams 4 KiB FIPS 180-4 SHA-256 digests (`Sha256::digestFileHex`), and explicitly tags every package `PkgSignatureStatus::UnverifiedStructureOnly`.

3. **Native PKG Center & Installation Manager (`modules/pkg_center/pkg_center_module.*`)**
   - Incremental non-blocking scanner (`beginScan`/`stepScan`) across `/dev_hdd0/packages`, app `downloads/`, and `/dev_usb000`–`/dev_usb007` (+ `/packages`), retaining invalid/corrupt PKGs with explicit diagnostic statuses.
   - Environment compatibility evaluator (`validateForEnvironment`) tailored for CFW vs PS3HEN (including FAT32 4 GiB warning).
   - Explicit two-step confirmation flow (`requestOperation` -> `Confirming` -> `confirmAndStart`), duplicate operation guard (`ErrorCode::PkgDuplicateRequest`), unplugged-source check (`ErrorCode::SourceUnavailable`), storage free-space validation (`IStorageSpaceProbe` / `sysFsGetFreeSize` / `statvfs`), bounded 64 KiB chunked `.part` transfer, post-copy source+staged SHA-256 verification, atomic rename, `.part` cleanup on failure/cancel, and persistent `config/pkg_history.tsv`.
   - Honest `Ps3UserlandPkgBackend` reporting `ErrorCode::NotImplemented` on direct silent install in PSL1GHT userland while supporting full XMB `/dev_hdd0/packages` staging on both CFW and HEN.
   - Safe `enqueueAuthorizedPkgDownload()` bridge to `DownloadQueue` that NEVER auto-installs downloaded PKGs.

4. **Bilingual DualShock 3 UI & Packaging Pipeline**
   - Enabled `DashboardSection::PkgCenter` (`Browser`, `Details`, `History` views + Confirmation / Progress / Result modal) and System Center CFW/HEN capability matrix in `DashboardModule` and `CoreEngine`.
   - Added 100%-parity English (LTR) & Arabic (RTL) strings to `localization/en.json` and `localization/ar.json`.
   - Updated `Makefile` (`release` target, `config/sfo.xml`), added `config/sfo.xml`, `scripts/build_release.sh`, `docs/USB_INSTALLATION_GUIDE.md`, and generated `NEXUS/release/ICON0.PNG`, spec-compliant binary `NEXUS/release/PARAM.SFO` (`TITLE=NEXUS`, `TITLE_ID=NEXUS0001`, `CATEGORY=HG`), `SHA256SUMS.txt`, and `BUILD_REPORT.md`.

---

## 2. Verification Evidence & Blocker Transparency

- **Host C++17 Suite (`make -C NEXUS clean-host && make -C NEXUS test-host`)**: **`227 / 227` PASS, `0` FAIL** (`-std=c++17 -O2 -Wall -Wextra -Werror -fno-exceptions -fno-rtti`).
- **Entrypoint Syntax Check (`source/main.cpp`)**: **PASS** (`-Wall -Wextra -Werror`).
- **`NEXUS.pkg` / `NEXUS.elf` / `NEXUS.self`**: **NOT GENERATED in container** because `ps3dev` (`ppu-g++`, `make_self_npdrm`, `pkg.py`) and `rpcs3` are unavailable in this environment. No fabricated binaries were produced.
