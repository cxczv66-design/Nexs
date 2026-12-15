# NEXUS Technical Architecture (Milestone 04)

## 1. Platform & Hardware Constraints

Sony PlayStation 3 imposes strict hardware boundaries that dictate every design decision in NEXUS:

| Subsystem | PS3 Hardware / LV2 Spec | Architectural Implication |
| :--- | :--- | :--- |
| CPU | Cell Broadband Engine (1x PPU @ 3.2 GHz, 2 hardware threads, Big-Endian PPC64) | Explicit Big-Endian/Little-Endian parsers (`PARAM.SFO` is LE, PNG `IHDR` & `\x7FPKG` headers are BE); `-fno-exceptions -fno-rtti`. |
| System RAM | 256 MB XDR Main Memory (~213 MB available to GameOS userland) | Bounded caches & streams: `FontEngine` (512 glyphs), `TextureCache` (32 textures / 24 MiB LRU), `ErrorLog` (64 entries), `CatalogJsonParser` (256 KiB / 64 items), `DownloadQueue` (16 jobs), `PkgParser` (`64 KiB` header cap / `64` metadata records), `PkgCenter` (`64 KiB` chunked copy). |
| Video RAM | 256 MB GDDR3 RSX VRAM | Double-buffered `1920x1080` XRGB8 (~16 MB) or `1280x720` (~7.4 MB) with shadow buffer alpha compositing. |
| Storage | `/dev_hdd0`, `/dev_usb000`–`007`, `/dev_bdvd` | Incremental non-blocking game & PKG scanning (`stepScan`), `.part` download/staging + SHA-256 verification before atomic rename, atomic temp+rename config/history writes. |
| Network | GameOS `libnet` + `libnetctl`, optional `libcurl` + `mbedTLS`/`PolarSSL` | Non-blocking background PPU worker (`sysThreadCreate` / `sysLwMutex`), strict TLS verification (never bypassed), HTTP-only socket fallback when TLS portlibs are absent. |
| OS Lifecycle | GameOS XMB overlay via `libsysutil` | `sysUtilCheckCallback()` pumped every frame to honor `SYSUTIL_EXIT_GAME`. |

## 2. Layered Module Architecture (Milestone 04)

```text
+-----------------------------------------------------------------------------+
|                             Active UI Modules                               |
| Dashboard | Store | Free Play | PKG Center (M4) | Library | System | Config |
+-----------------------------------------------------------------------------+
|   UiRenderer   |   ThemeEngine (5 Presets)   |   FontEngine   |  Textures   |
+----------------+-----------------------------+----------------+-------------+
|     GraphicsEngine (RSX, Scissor, Rounded Panels, Alpha Blit)               |
+--------------------------------------+--------------------------------------+
|   PadInput (DualShock 3)             |  LocalizationEngine + ArabicShaper   |
+--------------------------------------+--------------------------------------+
| StorageEngine | ConfigManager | ErrorLog | NetworkEngine + DownloadQueue    |
+---------------+---------------+----------+----------------------------------+
|     CompatibilityLayer (Multi-Signal CFW / HEN + 6-State Feature Matrix)    |
+-----------------------------------------------------------------------------+
|     PSL1GHT (librsx, libgcm_sys, libsysutil, libio, libnet, libnetctl)      |
+-----------------------------------------------------------------------------+
```

## 3. Active Subsystems (Milestones 01–04)

1. **Graphics Engine (`source/graphics/*`)**: Scissor clipping stack, vertical gradient + optional grid backdrop, anti-aliased rounded rectangles (`fillRoundedRect`, `drawRoundedPanel`), circles, ARGB8888 texture blitting, and safe-area overscan clamping.
2. **Theme Engine (`source/theme/*`)**: 5 presets (`NEXUS BLUE`, `CYBERPUNK PURPLE`, `PS5 DARK`, `NEON RED`, `CUSTOM THEME`), accent customization, background styles, animation/brightness controls, recovery reset, and persistent `config/theme.cfg`.
3. **Font Engine & Image Loader (`source/font/*`, `source/image/*`)**: Optional FreeType2 TTF + `libpng`/`zlib` PNG decoding (`<= 1920x1080`, `<= 4 MiB`), built-in 8x12 bitmap fallback, procedural fallback covers, and 32-entry / 24 MiB LRU `TextureCache`.
4. **Network Engine & Download Foundation (`source/network/*`)**: Non-blocking worker thread (`submitAsyncGet`, `pollAsyncResult`, `cancelActiveRequest`), `INetworkTransport` (`Ps3CurlTransport` with verified TLS, `Ps3HttpSocketTransport`, `MockNetworkTransport`), strict URL/header validation, FIPS 180-4 `Sha256`, `.part` staging, `206`-only range resume, and safe temp cleanup.
5. **NEXUS Store & Free Play (`modules/store/*`, `modules/free_play/*`)**: `ICatalogProvider` separating metadata (`[DEMO]`/`[REMOTE]`) from delivery, bounded JSON parsing, 6-category Free Play disclosures, and zero fake Play/Download buttons.
6. **Native PKG Center & Installation Manager (`modules/pkg_center/*`)**:
   - `PkgParser`: Bounded big-endian `\x7FPKG` header & metadata reader, truncation/size-mismatch checks, Content ID -> Title ID extraction, streaming SHA-256 verification, and honest `UnverifiedStructureOnly` signature flag.
   - `PkgCenterModule`: Non-blocking multi-root USB/HDD `.pkg` scanner, filter (`All`/`UsbOnly`/`HddOnly`/`ValidOnly`/`IssuesOnly`) & sort modes, environment-aware validation (`validateForEnvironment`), explicit confirmation workflow (`Confirming` -> `confirmAndStart()` -> chunked 64 KiB `.part` staging to `/dev_hdd0/packages/` -> post-copy SHA-256 verification -> atomic rename), duplicate operation guard, `IStorageSpaceProbe` space validation, honest `Ps3UserlandPkgBackend` (`supportsDirectInstall() == false`), `DownloadQueue` staging bridge (never auto-installs), and persistent `config/pkg_history.tsv`.
7. **Compatibility Layer & System Center (`source/compatibility/*`, `modules/system_center/*`)**: Multi-signal non-destructive CFW Cobra / CFW Standard / PS3HEN detection, `DetectionUnavailable` failure honesty, 8-entry 6-state `FeatureAvailability` matrix rendered in System Center, and strict `/dev_flash*` write protection.
8. **Game Library (`modules/game_library/*`)**: `PARAM.SFO` parser, incremental HDD0/USB scan, favorites, and recents.
