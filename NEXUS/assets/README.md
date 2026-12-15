# NEXUS Assets Directory

Organized by asset pipeline role for PS3 `USRDIR/assets/` packaging:

- `icons/` — Controller glyphs, module icons (RGBA32 PNG, Milestone 02 via `libpng`)
- `backgrounds/` — 1920x1080 and 1280x720 backdrop textures (Milestone 02)
- `covers/` — Cached game cover art stored under `/dev_hdd0/game/NEXUS0001/USRDIR/covers/`
- `fonts/` — Bilingual Arabic + Latin TrueType fonts (Milestone 02 via `freetype2`)
- `sounds/` — UI focus/confirm PCM/OGG audio cues (Milestone 02 via `libsysutil` / `audio`)

In Milestone 01, NEXUS renders all UI geometry and English/Arabic text directly via RSX/GCM and the built-in `font_atlas.hpp` so zero external assets are required to boot.
