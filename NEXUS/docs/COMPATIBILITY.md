# CFW & HEN Compatibility Analysis and Capability Matrix (Milestone 04)

## 1. Multi-Signal Environment Detection (`CompatibilityLayer`)

NEXUS performs non-destructive, read-only userland heuristic probing via `CompatibilityLayer::probeWithSignals()` and `CompatibilityLayer::detectEnvironment()` without invoking privileged LV2 syscalls (`peek`/`poke` syscalls 6/7) or unverified Cobra syscall 8 opcodes:

| Signal Probed | HEN Evidence | CFW Cobra Evidence | CFW Standard Evidence |
| :--- | :--- | :--- | :--- |
| `ps3hen_plugin.sprx` / `/dev_hdd0/hen` / `/dev_flash/vsh/resource/explore/xmb/category_hen.xml` | +1 HEN marker | — | — |
| `stage2.bin` / `stage2.cex` / `cobraload` | — | +1 Cobra marker | — |
| `/dev_hdd0/tmp/wm_config.bin` / `webftp_server.sprx` / `/dev_hdd0/packages` + CFW layout | — | Optional Cobra plugin hint | Standard CFW marker |
| **Classification Rule** | `>= 2` HEN markers & 0 CFW markers -> `Ps3Environment::Hen` | `>= 1` Cobra marker & 0 HEN markers -> `Ps3Environment::CfwCobra` | Standard CFW markers & 0 HEN/Cobra markers -> `Ps3Environment::CfwStandard` |

- **Conflict / Weak-Signal Rule**: Simultaneous HEN + CFW markers or a single isolated HEN marker resolves honestly to `Ps3Environment::Unknown` (`CAP_DETECTED` unset).
- **Failure Honesty**: If read-only `stat`/storage probing cannot access system paths on target, `CompatibilityLayer` records `DetectionUnavailable` (`RuntimeConfidence::DetectionUnavailable`) rather than inventing CFW or HEN.
- **Host Simulation**: Host test builds cleanly report `Ps3Environment::HostSimulation` (`RuntimeConfidence::HostSimulated`).

---

## 2. 6-State Feature Capability Matrix (`FeatureAvailability`)

Every runtime feature in `CompatibilityLayer::featureMatrix()` evaluates cleanly against six states:
`Supported`, `Unsupported`, `RequiresHenActivation`, `RequiresCfw`, `RequiresAdditionalDependency`, `Unknown`:

| Feature (`NexusFeatureId`) | CFW (Cobra) | CFW (Standard) | PS3HEN (HFW) | Host / Unknown |
| :--- | :--- | :--- | :--- | :--- |
| `UserlandStorage` (`HDD0` / `USB`) | `Supported` | `Supported` | `Supported` | `Supported` |
| `NetworkHttp` (`libnet`) | `Supported` | `Supported` | `Supported` | `Supported` (Mock on host) |
| `NetworkHttpsTls` (`libcurl` + TLS) | `Supported` / `RequiresAdditionalDependency` | `Supported` / `RequiresAdditionalDependency` | `Supported` / `RequiresAdditionalDependency` | `RequiresAdditionalDependency` unless `NEXUS_HAS_CURL` |
| `PkgBrowseAndValidate` (`PkgParser`) | `Supported` | `Supported` | `Supported` | `Supported` |
| `PkgXmbHddStaging` (`/dev_hdd0/packages`) | `Supported` | `Supported` | `RequiresHenActivation` | `Supported` (Host) / `Unknown` |
| `PkgDirectInstall` (`Ps3UserlandPkgBackend`) | `Unsupported` (No public syscall) | `Unsupported` (No public syscall) | `Unsupported` | `Unsupported` |
| `SystemFlashWrite` (`/dev_flash*`, `/dev_blind`) | `Unsupported` (Hard-blocked) | `Unsupported` (Hard-blocked) | `Unsupported` (Hard-blocked) | `Unsupported` (Hard-blocked) |
| `HardwareTempTelemetry` (LV2 / Cobra) | `RequiresCfw` (Intentionally unused) | `RequiresCfw` (Intentionally unused) | `Unsupported` | `Unsupported` |

---

## 3. Safety & Provenance Guarantees (Milestones 01 – 04)

1. **System & Staging Path Guard**: `CompatibilityLayer::isPathSafeForWrite()` blocks `/dev_flash*`, `/dev_blind`, `/dev_rewrite`, double-slash bypasses, and `..` traversal for configs, caches, `DownloadQueue`, and `PkgCenterModule` staging paths.
2. **PKG Verification Honesty**: `PkgParser` strictly verifies the `\x7FPKG` magic, header bounds (`<= 64 KiB`), metadata record bounds (`<= 64` entries), `totalSize == actualFileSize` (detecting truncated and oversized mismatches), and streaming FIPS 180-4 SHA-256 digests. Because NEXUS does not include NPDRM ECDSA/AES retail signature keys, every parsed package carries `PkgSignatureStatus::UnverifiedStructureOnly` (*"Signature: NOT verified"*).
3. **Explicit User Confirmation & Zero Auto-Install**: Remote downloads queued via `PkgCenterModule::enqueueAuthorizedPkgDownload()` or staged locally via `requestOperation()` -> `confirmAndStart()` NEVER auto-install. Users always confirm before staging and install via XMB **Package Manager**.
4. **Universal Single-Package Target (`NEXUS.pkg`)**: Built with NPDRM-free homebrew packaging (`config/sfo.xml`, `TITLE_ID=NEXUS0001`, `CATEGORY=HG`) so the same binary package runs under both CFW and enabled PS3HEN.

---

## 4. Known Limitations & Honest Status (Milestone 04)

1. **PS3 Cross-Compilation, RPCS3, and Real Hardware Not Executed in Container**: This Linux x86_64 environment lacks `ps3dev`/`ppu-g++`, `make_self_npdrm`, `pkg.py`, and `rpcs3`. All Milestone 04 C++17 modules compile cleanly with `-Wall -Wextra -Werror` and pass the full host verification suite; native `NEXUS.elf`, `NEXUS.self`, and `NEXUS.pkg` generation requires executing `./scripts/build_release.sh` inside a `ps3dev` environment.
2. **Direct In-App PKG Extraction/Install**: Left honestly `Unsupported` (`ErrorCode::NotImplemented`) in `Ps3UserlandPkgBackend` until a verified PS3 CFW/HEN VSH/syscall installation backend is available and tested on real hardware; XMB staging to `/dev_hdd0/packages/` works universally on both CFW and HEN.
3. **Remaining M04+ Deferred Modules**: `Downloads`, `Disc Center`, and `File Manager` remain honestly marked *"In Development"* (zero fake UI controls).
