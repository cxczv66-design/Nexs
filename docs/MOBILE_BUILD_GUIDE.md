# NEXUS — Android Phone Build & Download Guide (Zero Terminal Commands)

You do **not** need a PC, Linux terminal, or local PS3 compiler to build `NEXUS.pkg`.  
GitHub Actions compiles the native PlayStation 3 C++ source inside a clean Linux + `PSL1GHT` container and gives you a ready-to-install `NEXUS.pkg` file right in your Android phone's browser.

---

## Step 1 — Upload the Project to GitHub (from Android)

1. Open Chrome (or any mobile browser) on your Android phone and sign in at **https://github.com**.
2. Create a new repository (or open your existing NEXUS repository) with default branch **`main`**.
3. Make sure the uploaded repository contains:
   - `.github/workflows/ps3-release.yml`
   - `NEXUS/` (including `Makefile`, `source/`, `modules/`, `assets/`, `config/`, `scripts/`)
   - `docs/MOBILE_BUILD_GUIDE.md`
4. Push or upload the files to the **`main`** branch.

---

## Step 2 — Open the Repository & Watch the Automated Build

1. Open your repository page on GitHub in your Android browser.
2. Tap the **Actions** tab near the top of the page. *(If you are on a narrow phone screen, tap the `...` menu or scroll the tabs horizontally to find **Actions**.)*
3. Tap the workflow named **`NEXUS PS3 Release`**.
4. You will see a workflow run triggered automatically by your push to `main`:
   - Yellow spinning icon = building now (usually takes ~1–3 minutes).
   - Green checkmark = build + strict `.pkg` verification succeeded.
   - *(Optional)* To start a build manually at any time, tap **Run workflow** -> **Run workflow** while inside `NEXUS PS3 Release`.

---

## Step 3 — Download `NEXUS.pkg` on Your Android Phone

### Option A — Download from Workflow Artifacts (Every Push to `main`)

1. Tap the completed green **`NEXUS PS3 Release`** run.
2. Scroll down to the **Artifacts** section.
3. Tap **`NEXUS-PS3-RELEASE`** to download `NEXUS-PS3-RELEASE.zip` (note: you must be signed in to GitHub to download workflow artifacts).
4. Open the **Files** app (or ZArchiver) on your Android phone, open `Downloads`, and **Extract** `NEXUS-PS3-RELEASE.zip`.
5. Inside the extracted folder, you will find:
   - **`NEXUS.pkg`** — the installable PlayStation 3 package (`TITLE_ID: NEXUS0001`)
   - `NEXUS.elf` and `NEXUS.self` — native PowerPC64 PS3 executables
   - `SHA256SUMS.txt` — cryptographic checksums
   - `BUILD_REPORT.md` — toolchain, compiler version, and validation summary
   - `USB_INSTALLATION_GUIDE.md` — console installation instructions
   - `ps3_build.log` — full compilation log

### Option B — Direct `NEXUS.pkg` Download via GitHub Releases (When Tagged `v*`)

1. If you create a release tag starting with `v` (for example `v1.0.0` via GitHub **Releases -> Draft a new release**), the workflow automatically creates a GitHub Release.
2. Open **Releases** on your repository page and tap **`NEXUS.pkg`** directly under **Assets** — no ZIP extraction needed.

---

## Step 4 — Copy to a USB Drive & Install on PlayStation 3

1. Connect a **FAT32 (MBR)** USB flash drive to your Android phone using a **USB-C / OTG adapter** (or transfer `NEXUS.pkg` to any USB drive).
2. Copy **`NEXUS.pkg`** to the root of the USB drive (`USB:/NEXUS.pkg`) or inside `USB:/packages/NEXUS.pkg`.
3. Safely eject the USB drive and plug it into the **rightmost USB port** on your PS3 (`/dev_usb000`).
4. Install on your console:
   - **PS3 CFW (Evilnat / Rebug / Cobra)**: Go to **Game -> Package Manager -> Install Package Files -> Standard** -> select **`NEXUS.pkg`** and press **Cross (X)**.
   - **PS3HEN (HFW)**: First select **Game -> Enable HEN** and wait for HEN to activate, then open **Game -> Package Manager -> Install Package Files -> Standard** -> select **`NEXUS.pkg`** and press **Cross (X)**.
5. Launch **NEXUS (`NEXUS0001`)** from the **Game** column on XMB.
