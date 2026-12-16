#pragma once

#include "nexus_types.hpp"

namespace nexus {

// Milestone 01 Game Database schema contract.
// Populated by Library, Store, Free Play, and Disc Manager in Milestones 02-04.
enum class GameSource : u8 {
    Unknown = 0,
    Hdd0Iso,
    Hdd0Folder,
    Hdd0NpDrm,
    UsbFat32,
    OpticalBdvd,
    RemoteStore,
    MergedCatalog
};

struct GameEntry {
    char titleId[16];     // e.g. "BLES00000" or "NPUB00000"
    char title[128];      // Display title (UTF-8)
    char path[256];       // VFS path or remote manifest ID
    u64 sizeBytes;
    GameSource source;
    bool favorite;
    u32 playCount;
};

} // namespace nexus
