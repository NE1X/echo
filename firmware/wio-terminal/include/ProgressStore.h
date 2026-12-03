#pragma once
#include "GravityShift.h"
#include "Sensors.h"
namespace echo {
struct PendingScore {
    uint32_t sequence = 0, campaign = 0;
    GravityStats stats;
    bool lightbound = false;
    Result result = Result::Ready;
    uint8_t gates = 0;
    uint8_t level = 0, rating = 0;
};
struct StoredProgress {
    uint32_t magic = 0x45434834, version = 1, generation = 0, epoch = 0, sequence = 0, campaign = 1;
    uint8_t unlocked = 1, completed = 0, best[5]{}, count = 0;
    bool buttonsOnly = false;
    char token[64]{};
    PendingScore events[64];
    uint32_t checksum = 0;
};
class ProgressStore {
  public:
    bool begin();
    bool save();
    bool complete(const GravityShift &game);
    bool recordLightbound(const GameEvent &event);
    bool acknowledge();
    bool newCampaign();
    StoredProgress value;
    bool available = false, healthy = false;
    char deviceId[40]{};

  private:
    bool read(const char *path, StoredProgress &out);
};
} // namespace echo
