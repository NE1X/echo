#include "ProgressStore.h"
#include <SPI.h>
#include <Seeed_FS.h>
#include "SD/Seeed_SD.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>
namespace echo {
namespace {
StoredProgress scratch; // bounded static scratch, not a 4 KiB stack temporary
uint32_t crc(const StoredProgress &v) {
    uint32_t c = 0xffffffff;
    const auto *p = reinterpret_cast<const uint8_t *>(&v);
    for (size_t i = 0; i < offsetof(StoredProgress, checksum); ++i) {
        c ^= p[i];
        for (int b = 0; b < 8; ++b)
            c = (c >> 1) ^ (0xedb88320u & -(c & 1));
    }
    return ~c;
}
} // namespace
bool ProgressStore::read(const char *path, StoredProgress &out) {
    File f = SD.open(path, FILE_READ);
    if (!f)
        return false;
    bool ok = f.size() == sizeof(out) &&
              f.read(reinterpret_cast<uint8_t *>(&out), sizeof(out)) == sizeof(out);
    f.close();
    return ok && out.magic == 0x45434834 && out.version == 1 && out.count <= 64 &&
           out.unlocked >= 1 && out.unlocked <= 5 && out.checksum == crc(out);
}
bool ProgressStore::begin() {
#ifdef ECHO_STORAGE_HOST
    strcpy(deviceId, "host-storage-test");
#else
    // Same SAMD51 unique serial addresses as the pinned Seeed USB core.
    snprintf(deviceId, sizeof(deviceId), "wio-%08lx%08lx%08lx%08lx",
             *reinterpret_cast<volatile unsigned long *>(0x008061FC),
             *reinterpret_cast<volatile unsigned long *>(0x00806010),
             *reinterpret_cast<volatile unsigned long *>(0x00806014),
             *reinterpret_cast<volatile unsigned long *>(0x00806018));
#endif
    available = SD.begin(SDCARD_SS_PIN, SDCARD_SPI);
    if (!available)
        return false;
    bool a = read("/echo-a.dat", value), b = read("/echo-b.dat", scratch);
    if (b && (!a || scratch.generation > value.generation))
        value = scratch;
    if (!a && !b) {
        value = StoredProgress{};
#ifdef ECHO_STORAGE_HOST
        value.epoch = 0x12345678;
#else
        MCLK->APBCMASK.reg |= MCLK_APBCMASK_TRNG;
        TRNG->CTRLA.reg = TRNG_CTRLA_ENABLE;
        uint32_t began = millis();
        while (!(TRNG->INTFLAG.reg & TRNG_INTFLAG_DATARDY) && millis() - began < 20) {
        }
        if (!(TRNG->INTFLAG.reg & TRNG_INTFLAG_DATARDY)) {
            healthy = false;
            return false;
        }
        value.epoch = TRNG->DATA.reg;
#endif
        return save();
    }
    healthy = true;
    return true;
}
bool ProgressStore::save() {
    if (!available) {
        healthy = false;
        return false;
    }
    const uint32_t previousGeneration = value.generation, previousChecksum = value.checksum;
    ++value.generation;
    value.checksum = crc(value);
    const char *path = value.generation % 2 ? "/echo-a.dat" : "/echo-b.dat";
    SD.remove(path);
    File f = SD.open(path, FILE_WRITE);
    if (!f) {
        value.generation = previousGeneration;
        value.checksum = previousChecksum;
        healthy = false;
        return false;
    }
    bool ok = f.write(reinterpret_cast<const uint8_t *>(&value), sizeof(value)) == sizeof(value);
    f.flush();
    f.close();
    healthy = ok && read(path, scratch) && scratch.generation == value.generation;
    if (!healthy) {
        // Invalidate the attempted alternate slot, preserving the previous generation.
        SD.remove(path);
        value.generation = previousGeneration;
        value.checksum = previousChecksum;
    }
    return healthy;
}
bool ProgressStore::complete(const GravityShift &game) {
    if (!game.position.won)
        return false;
    if (value.count >= 64)
        return false; // never overwrite unsynchronised events
    auto before = value;
    auto &e = value.events[value.count++];
    e = PendingScore{};
    e.sequence = ++value.sequence;
    e.campaign = value.campaign;
    e.stats = game.stats;
    e.level = game.levelIndex;
    e.rating = game.rating();
    value.completed |= 1 << e.level;
    if (value.best[e.level] < e.rating)
        value.best[e.level] = e.rating;
    if (e.level + 2 > value.unlocked)
        value.unlocked = e.level < 4 ? e.level + 2 : 5;
    if (!save()) {
        value = before;
        return false;
    }
    return true;
}
bool ProgressStore::recordLightbound(const GameEvent &event) {
    if (value.count >= 64)
        return false;
    auto before = value;
    auto &e = value.events[value.count++];
    e = PendingScore{};
    e.lightbound = true;
    e.result = event.result;
    e.gates = event.gatesCrossed;
    e.sequence = ++value.sequence;
    e.stats.instructions = event.movement_count;
    e.stats.durationMs = event.duration_ms;
    if (!save()) {
        value = before;
        return false;
    }
    return true;
}
bool ProgressStore::newCampaign() {
    auto old = value.campaign;
    ++value.campaign;
    if (!save()) {
        value.campaign = old;
        return false;
    }
    return true;
}
bool ProgressStore::acknowledge() {
    if (!value.count)
        return true;
    auto first = value.events[0];
    --value.count;
    memmove(value.events, value.events + 1, value.count * sizeof(PendingScore));
    if (save())
        return true;
    memmove(value.events + 1, value.events, value.count * sizeof(PendingScore));
    value.events[0] = first;
    ++value.count;
    return false;
}
} // namespace echo
