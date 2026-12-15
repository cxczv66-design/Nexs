# NEXUS — PlayStation 3 USB Installation Guide (CFW & PS3HEN)

**Package Name**: `NEXUS.pkg`  
**Title / Title ID**: `NEXUS` / `NEXUS0001`  
**Category**: `HG` (HDD Game / Homebrew)  
**Content ID**: `UP0001-NEXUS0001_00-0000000000000001`  
**Target Firmware**: PS3 CFW (4.8x–4.9x, Cobra & Standard) & PS3HEN (3.x on HFW 4.8x–4.9x)

> **Important Note on Build Environment**: `NEXUS.pkg` must be built in an environment with `ps3dev` + `PSL1GHT` installed (`cd NEXUS && ./scripts/build_release.sh`). Verify `release/SHA256SUMS.txt` after building `NEXUS.pkg` before copying it to USB.

---

## 1. USB Flash Drive Requirements

1. **Filesystem**: **FAT32** (not NTFS, not exFAT).
2. **Partition Table**: **MBR (Master Boot Record)** — PlayStation 3 XMB does **not** mount GPT USB drives reliably.
3. **USB Port**: Insert into the **rightmost USB port** on the PS3 front panel (`/dev_usb000`) for maximum compatibility.
4. **4 GiB FAT32 File Size Limit**: Standard FAT32 supports individual files up to `4 GiB - 1 byte`. `NEXUS.pkg` itself is a lightweight C++ homebrew application well under that limit. For third-party `.pkg` files larger than 4 GiB, stage/verify them into `/dev_hdd0/packages/` via PS3 FTP/HTTP (`DownloadQueue`) rather than raw FAT32 USB copy.

---

## 2. Prepare the USB Drive

1. Format the USB drive as **FAT32 (MBR)**.
2. Copy `NEXUS.pkg` (generated via `./scripts/build_release.sh` or `make release`) to either:
   - USB root: `USB:/NEXUS.pkg` (`/dev_usb000/NEXUS.pkg`), **or**
   - Standard packages folder: `USB:/packages/NEXUS.pkg` (`/dev_usb000/packages/NEXUS.pkg`).
3. Verify the SHA-256 checksum of `NEXUS.pkg` against `NEXUS/release/SHA256SUMS.txt` on your PC before ejecting the USB drive cleanly:
   - Linux/macOS: `sha256sum NEXUS.pkg`
   - Windows PowerShell: `Get-FileHash NEXUS.pkg -Algorithm SHA256`

---

## 3. Installing on CFW (Custom Firmware — Evilnat / Rebug / Cobra / Standard)

1. Boot the PS3 normally into XMB.
2. Insert the FAT32 USB drive into `/dev_usb000` (rightmost port).
3. Navigate to the **Game** column on XMB -> open **Package Manager**.
4. Select **Install Package Files** -> **Standard** (reads USB root `NEXUS.pkg`) or **PS3 System Storage** (if staged to `/dev_hdd0/packages`).
5. Highlight **NEXUS** (`NEXUS.pkg`) and press **Cross (X)** to install.
6. After installation finishes, **NEXUS (`NEXUS0001`)** appears under the **Game** column on XMB.

---

## 4. Installing on PS3HEN (Homebrew Enabler on HFW)

1. Boot the PS3 into XMB and insert the FAT32 USB drive into `/dev_usb000` (rightmost port).
2. **CRITICAL**: Under the **Game** column, select **Enable HEN** and wait until HEN activation completes and returns to XMB. *(Package Manager and homebrew `EBOOT.BIN` execution fail on HFW until HEN is enabled.)*
3. Navigate to **Game** -> **Package Manager** -> **Install Package Files** -> **Standard**.
4. Select **NEXUS.pkg** and press **Cross (X)** to install.
5. Whenever you reboot the PS3, remember to run **Enable HEN** first before launching **NEXUS** from the XMB **Game** column.

---

## 5. Verifying Installation & Using NEXUS PKG Center

1. Launch **NEXUS** from the XMB **Game** column (`NEXUS0001`).
2. Check **System Center** (`R1` to System) to inspect the multi-signal environment detection (`PS3 HEN`, `CFW (Cobra)`, `CFW (Standard)`, or `Unknown`) and the 8-item CFW/HEN capability matrix.
3. Open **PKG Center** (`PKG Center` tab) to:
   - Scan `/dev_usb000`–`/dev_usb007` and `/dev_hdd0/packages` for `.pkg` packages.
   - Inspect bounded `\x7FPKG` header metadata (Content ID, Title ID, type/revision, size bounds, and honest `Signature: NOT verified` badge).
   - Compute full SHA-256 digests (`[R2]`).
   - Stage verified packages into `/dev_hdd0/packages/` (`[X] -> Confirm`) so they appear cleanly under XMB **Package Manager -> Install Package Files -> PS3 System Storage**.
   - Direct userland PKG install (`[L2]`) intentionally reports **Not Implemented** (`ErrorCode::NotImplemented`) because GameOS does not provide a public unprivileged `PSL1GHT` direct-install syscall; staging + XMB Package Manager keeps installation safe on both CFW and HEN.

---

## 6. Troubleshooting Common PS3 PKG Error Codes

| PS3 Error Code | Meaning / Cause | Resolution |
| :--- | :--- | :--- |
| **`80029567`** | Package installation blocked / HEN not enabled or corrupted PKG | On HFW, run **Enable HEN** before installing or launching. Re-check SHA-256 on USB. |
| **`80029563`** | Invalid or incomplete PKG header / signature mismatch | Verify `NEXUS.pkg` was packed with `pkg.py` (NPDRM-free/debug homebrew format) and matches `SHA256SUMS.txt`. |
| **`80010038`** | Corrupted EBOOT / missing `PARAM.SFO` or failed `SELF` boot | Ensure `make release` built `EBOOT.BIN` via `make_self_npdrm` and `PARAM.SFO` from `config/sfo.xml`. Re-copy via FAT32 MBR USB. |
| **`80029564`** | Insufficient `/dev_hdd0` storage or interrupted USB read | Free space on `/dev_hdd0`, switch USB to the rightmost port (`/dev_usb000`), or stage via `/dev_hdd0/packages`. |
