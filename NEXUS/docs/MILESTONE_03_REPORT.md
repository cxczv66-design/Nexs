# NEXUS — Milestone 03 Engineering Report

**Milestone**: 03 — Network Engine + NEXUS Store + Free Play  
**Status**: Complete on Host C++17 Verification (`179 / 179` unit tests PASS); PS3 PPU cross-compilation and RPCS3/hardware execution require an external `ps3dev`/`PSL1GHT` toolchain (not installed in container).

---

## 1. Summary of Implemented Systems

1. **Modular `NetworkEngine` (`source/network/network_engine.hpp`, `source/network/network_engine.cpp`)**
   - Full lifecycle (`init`, `shutdown`, `refreshConnectionState`) with `libnet` (`netInitialize`/`netDeinitialize`) and `libnetctl` (`netCtlInit`/`netCtlTerm`/`netCtlGetState`) on PS3 GameOS.
   - HTTP & HTTPS transport layer:
     - When `PORTLIBS_PPU` provides `libcurl` + `mbedTLS` or `PolarSSL` (`-DNEXUS_HAS_CURL`), uses `curl_easy` with strict `CURLOPT_SSL_VERIFYPEER=1L` and `CURLOPT_SSL_VERIFYHOST=2L` (never disables certificate verification).
     - When `libcurl` is absent on PS3, provides a bounded PSL1GHT BSD socket `http://` client and strictly refuses `https://` with `ErrorCode::TlsVerificationFailed` rather than silently bypassing TLS.
     - Provides `INetworkTransport` and deterministic `MockNetworkTransport` for host unit testing (default host build remains honestly offline without a custom mock).
   - Non-blocking background worker thread (`sysThreadCreate`/`sysLwMutex*` on PS3; `std::thread`/`std::mutex` on host) with `submitAsyncGet`, `pollAsyncResult`, `cancelActiveRequest`, and safe worker join on `shutdown()`.
   - Strict `parseHttpUrl`, `parseContentRangeHeader`, `parseHttpResponseHeader`, response byte limits, and configurable timeouts.

2. **Download Foundation (`source/network/download_job.hpp`, `source/network/download_job.cpp`)**
   - `DownloadJob` and bounded `DownloadQueue` (`kMaxJobs = 16`) with staging `.part` paths verified through `CompatibilityLayer::isPathSafeForWrite()` (blocking `/dev_flash*` and `..` traversal).
   - Built-in zero-dependency FIPS 180-4 `Sha256` verification (`digestHexString`, `digestFileHex`, `equalsHexIgnoreCase`) enforced before finalizing `.part` -> destination.
   - Safe range-resume ONLY when the server advertises `Accept-Ranges: bytes` AND returns HTTP `206` with matching `Content-Range` start offset; non-resumable `200` responses restart cleanly from byte 0.
   - Explicit cancellation (`cancelAndCleanup`) removes `.part` staging files. Does **not** install or execute PKGs.

3. **Extensible Catalog & `NEXUS Store` (`modules/store/catalog_provider.*`, `modules/store/store_module.*`, `assets/catalog/demo_store.json`)**
   - `ICatalogProvider` separates catalog metadata from package delivery (`LocalDemoCatalogProvider` + `RemoteCatalogProvider`).
   - Structured bounded JSON parser (`CatalogJsonParser`, 256 KiB cap, 64 items cap) validates URLs and strips any delivery URLs from `local_demo` entries.
   - Bundled `assets/catalog/demo_store.json` provides 4 clearly marked `[DEMO]` entries (`packageUrl: ""`, zero fabricated games, prices, or fake download URLs).
   - Supports featured highlight, category filter (`All`, `Homebrew`, `Utilities`, `Themes`, `Demonstration`), case-insensitive search, non-blocking remote refresh (`beginRemoteRefresh`/`pollRemoteRefresh`), lazy `TextureCache` artwork fallback, and detailed metadata modal (`version`, `compatibility`, `type`, `size`, `source`, `license`, `installRequirement`, `availability`).

4. **`Free Play` (`modules/free_play/free_play_module.*`, `assets/catalog/free_play_demo.json`)**
   - Supports the 6 required categories: `NativeHomebrew`, `VerifiedFreeToPlay`, `PublicDomain`, `OpenSource`, `BrowserBased`, `StreamingService`.
   - Every entry carries an explicit `ExecutionMethod` (`NativePs3Executable`, `RequiresInstallation`, `RequiresDisc`, `RequiresExternalService`, `CatalogEntryOnly`, `NotCurrentlySupported`).
   - Browser-based and streaming service entries explicitly disclose `NotCurrentlySupported` on native PS3 homebrew, with zero fake Play buttons.

5. **Dashboard, System Center, Localization & Build Integration**
   - `DashboardModule` enables `Store` and `FreePlay` sections with PS5/Cyberpunk Neon styling, Top Bar localized live `NetworkEngine` status, `L2`/`R2`/`Select`/`X`/`O` controls, detail modals, and full English (LTR) + Arabic (RTL) dictionaries in `localization/en.json` and `localization/ar.json`.
   - `CoreEngine` initializes and polls `NetworkEngine` + `StoreModule` non-blockingly and cleanly joins the worker thread in `shutdown()`.

---

## 2. Explicit Scope Exclusions Respected

- No PKG installation or automatic PKG execution.
- No disc dumping, ISO mounting, or CFW/HEN security bypasses.
- No browser/WebGL or cloud streaming emulation.
- No unverified LV2 syscalls or disabled TLS certificate checks.

---

## 3. Verification Evidence

- **Host C++17 Test Suite (`cd NEXUS && make clean-host && make test-host`)**: **`179 / 179` PASS, `0` FAIL** (`-std=c++17 -O2 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -DNEXUS_HOST_BUILD`, `-pthread`).
- **Entrypoint Syntax Check (`source/main.cpp`)**: PASS with `-Wall -Wextra -Werror -fno-exceptions -fno-rtti`.
- **PS3 Native Cross-Compile (`ppu-g++`) & Runtime (RPCS3 / Hardware)**: **Not executed in container** (`ps3dev` and `rpcs3` are not installed in this Linux x86_64 environment).
