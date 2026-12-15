# NEXUS Planned Ecosystem Modules

All 18 modules implement `nexus::INexusModule` (`modules/module_interface.hpp`) and declare their required `CapabilityFlags` up front so HEN vs. CFW restrictions are enforced consistently.

| # | Directory / Planned Module | Milestone | Required Capabilities |
| :--- | :--- | :--- | :--- |
| 01 | Home Dashboard (`core`) | M1 (Shell) / M2 (Full) | None |
| 02 | `store/` — NEXUS Store | M3 | `CAP_NETWORK_HTTP`, `CAP_HDD0_WRITE` |
| 03 | `free_play/` — Free Play | M3 | `CAP_NETWORK_HTTP`, `CAP_HDD0_WRITE` |
| 04 | `library/` — Game Library | M2 | `CAP_HDD0_READ`, `CAP_USB_ACCESS` |
| 05 | `download_manager/` — Download Manager | M3 | `CAP_NETWORK_HTTP`, `CAP_HDD0_WRITE` |
| 06 | `pkg_manager/` — PKG Manager | M4 | `CAP_HDD0_WRITE`, `CAP_PKG_INSTALL` |
| 07 | `disc_manager/` — Disc Manager | M4 | `CAP_BDVD_READ`, `CAP_HDD0_WRITE` |
| 08 | `file_manager/` — File Manager | M4 | `CAP_HDD0_WRITE`, `CAP_USB_ACCESS` |
| 09 | `mod_manager/` — Mod Manager | M5 | `CAP_HDD0_WRITE` |
| 10 | `save_manager/` — Save Manager | M4 | `CAP_HDD0_WRITE`, `CAP_USB_ACCESS` |
| 11 | `update_center/` — Update Center | M3 | `CAP_NETWORK_HTTP`, `CAP_HDD0_WRITE` |
| 12 | `cover_studio/` — Cover Studio | M5 | `CAP_HDD0_WRITE` |
| 13 | `system_center/` — System Center | M2 | `CAP_TEMP_READ`, `CAP_FAN_CONTROL` (CFW) |
| 14 | `storage_analyzer/` — Storage Analyzer | M4 | `CAP_HDD0_READ` |
| 15 | `backup_center/` — Backup Center | M5 | `CAP_HDD0_WRITE`, `CAP_USB_ACCESS` |
| 16 | `theme_engine/` — Theme Engine | M2 | `CAP_HDD0_READ` |
| 17 | `network_center/` — Network Center | M3 | `CAP_NETWORK_HTTP` |
| 18 | `favorites/` — Favorites & Recently Played | M2 | `CAP_HDD0_WRITE` |

Subdirectories exist for primary modules targeted in Milestones 02–04; no fake module implementations are shipped in Milestone 01.
