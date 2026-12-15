# Dependencies & Toolchain Matrix

## 1. Required Toolchain

| Component | Purpose | Target Architecture | License |
| :--- | :--- | :--- | :--- |
| **ps3toolchain / PS3DEV** | GCC/G++ PPU/SPU cross-compiler (`ppu-gcc`, `ppu-g++`), binutils, newlib | PowerPC64 PPU (Big-Endian) | GPL / Newlib BSD |
| **PSL1GHT (v2)** | Open-source PS3 userland SDK (`librsx`, `libgcm_sys`, `libsysutil`, `libsysmodule`, `libio`, `libnet`, `libnetctl`) | PS3 GameOS Userland | MIT / zlib-like |
| **ps3tools** | `fself.py` / `make_self_npdrm`, `sfo.py`, `pkg.py` for SELF/PKG packaging | Host build tools | GPLv2 / MIT |
| **GNU Make** | Deterministic build orchestration | Host | GPLv3 |

## 2. Optional `ps3libraries` & Built-In Fallbacks (Milestones 02–03)

The `Makefile` auto-detects `$(PORTLIBS_PPU)` (defaulting to `$(PSL1GHT)/portlibs/ppu`):

| Library | Status in M03 | Compile Flag | Purpose & Fallback Behavior | License |
| :--- | :--- | :--- | :--- | :--- |
| **freetype2** | Integrated (`ps3libraries`) | `-DNEXUS_HAS_FREETYPE` | Anti-aliased TTF rendering (`nexus_latin.ttf`, `nexus_arabic.ttf`) with 512-glyph LRU cache. Falls back automatically to built-in 8x12 scaled bitmap atlas (`font_atlas`). | FTL / GPLv2 |
| **libpng** | Integrated (`ps3libraries`) | `-DNEXUS_HAS_LIBPNG` | Bounded PNG decoding (`<= 1920x1080`, `<= 4 MiB`). Falls back cleanly to procedural cover cards (`ImageLoader::generateFallbackCover`). | libpng License |
| **libcurl + mbedTLS/PolarSSL** | Integrated (`ps3libraries`, M03) | `-DNEXUS_HAS_CURL` | HTTP/HTTPS transfer for `NetworkEngine` with mandatory peer verification (`CURLOPT_SSL_VERIFYPEER=1L`, `CURLOPT_SSL_VERIFYHOST=2L`). If absent, falls back to PSL1GHT BSD socket `http://`-only transport (`https://` returns `TlsVerificationFailed`). | curl (MIT-like) / Apache-2.0 / GPLv2 |
| **zlib** | Integrated (`ps3libraries`) | Linked (`-lz`) | Required by `libpng` and `libcurl` compression. | zlib License |
| **Sha256** | Built-in (M03) | Always active | Self-contained FIPS 180-4 SHA-256 verification inside `source/network/download_job.cpp`. | Apache-2.0 |
| **json_reader & catalog parsers** | Built-in | Always active | Bounded UTF-8 JSON parsers (`source/localization/json_reader.*`, `modules/store/catalog_provider.*`, `modules/free_play/free_play_module.*`). | Apache-2.0 |
| **arabic_shaper** | Built-in | Always active | Arabic contextual shaping and single-line RTL ordering (`source/localization/arabic_shaper.*`). | Apache-2.0 |

## 3. Host Testing Dependencies

- **g++ (C++17)** + **POSIX pthreads (`-pthread`)**: Used by `make test-host` for `NetworkEngine` worker-thread testing and host unit verification (`179 / 179` tests).

## 4. Planned Libraries for Milestone 04+

| Library | Planned Milestone | Purpose | Notes |
| :--- | :--- | :--- | :--- |
| **libjpeg-turbo** | M4 | Optional JPEG cover art decoding | Standard `ps3libraries` |
| **sqlite3** | M4 | Persistent download history / metadata index | Compile with LV2 mutex or `SQLITE_THREADSAFE=0` |
