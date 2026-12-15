#include "core/nexus_engine.hpp"

#if !defined(NEXUS_HOST_BUILD) && (defined(__lv2__) || defined(__PPU__))
#include <sys/process.h>
// Standard PSL1GHT PPU process parameters: priority 1001, 1 MiB stack
SYS_PROCESS_PARAM(1001, 0x100000);
#endif

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    nexus::CoreEngine engine;
    const nexus::Result res = engine.init();
    if (!res.ok()) {
        engine.shutdown();
        return -1;
    }

    engine.run();
    engine.shutdown();
    return 0;
}
