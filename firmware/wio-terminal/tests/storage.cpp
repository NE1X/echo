#include "ProgressStore.h"
#include <Seeed_FS.h>
#include <cassert>
#include <cstdio>
namespace fs {
SDFS SD;
int failAfter = -1;
} // namespace fs
using namespace echo;
int main() {
    ProgressStore store;
    assert(store.begin());
    GameEvent lb{0, 30000, 62, Result::Won, 2};
    assert(store.recordLightbound(lb));
    assert(store.value.events[0].lightbound);
    assert(store.acknowledge());
    GravityShift g;
    g.start(0);
    g.position.won = true;
    g.stats.instructions = 6;
    g.stats.cells = 45;
    g.stats.durationMs = 18000;
    assert(store.complete(g));
    assert(!store.value.events[0].lightbound);
    ProgressStore reboot;
    assert(reboot.begin());
    assert(reboot.value.count == 1);
    assert(reboot.value.best[0] == 3);
    assert(reboot.value.unlocked == 2);
    assert(reboot.value.events[0].sequence == store.value.events[0].sequence);
    fs::failAfter = 16;
    const auto persistedGeneration = store.value.generation;
    assert(!store.complete(g));
    assert(store.value.count == 1);
    assert(store.value.generation == persistedGeneration);
    assert(!store.complete(g)); // repeated failures must not alternate over the valid slot
    assert(store.value.generation == persistedGeneration);
    ProgressStore afterFailure;
    assert(afterFailure.begin());
    assert(afterFailure.value.count == 1);
    fs::failAfter = -1;
    for (int i = 1; i < 64; ++i)
        assert(afterFailure.complete(g));
    assert(afterFailure.value.count == 64);
    assert(!afterFailure.complete(g));
    auto first = afterFailure.value.events[0].sequence;
    fs::failAfter = 16;
    assert(!afterFailure.acknowledge());
    assert(afterFailure.value.count == 64);
    assert(afterFailure.value.events[0].sequence == first);
    fs::failAfter = -1;
    assert(afterFailure.acknowledge());
    assert(afterFailure.value.count == 63);
    ProgressStore finalBoot;
    assert(finalBoot.begin());
    assert(finalBoot.value.count == 63);
    puts("PASS: mixed-game slot reuse, reboot progress/queue, CRC fallback after truncated write, "
         "full queue, ack rollback.");
}
