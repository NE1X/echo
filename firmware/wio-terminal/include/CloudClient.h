#pragma once
#include "Lightbound.h"

namespace echo {
enum class NetworkState : uint8_t { Offline, Connecting, Online };
struct DeviceIdentity { const char* deviceId; };
struct CloudSnapshot { uint32_t affection; char relationship[24]; };
struct AiReply { char text[160]; uint8_t emotion; };

// Device transports use independent bearer authentication; owner and provider secrets
// never belong to this interface. uploadGame queues a local result for later syncing.
class CloudClient {
public:
    virtual ~CloudClient() = default;
    virtual NetworkState state() const = 0;
    virtual bool connectWifi() = 0;
    virtual bool authenticate(const DeviceIdentity&) = 0;
    virtual bool sync(CloudSnapshot&) = 0;
    virtual bool fetchReply(AiReply&) = 0;
    virtual bool uploadGame(const GameEvent&) = 0;
};

class OfflineCloudClient final : public CloudClient {
public:
    NetworkState state() const override { return NetworkState::Offline; }
    bool connectWifi() override { return false; }
    bool authenticate(const DeviceIdentity&) override { return false; }
    bool sync(CloudSnapshot&) override { return false; }
    bool fetchReply(AiReply&) override { return false; }
    bool uploadGame(const GameEvent&) override { return false; }
};

class EventLog {
public:
    static constexpr uint8_t Capacity = 8;
    void append(GameEvent event) {
        event.sequence = ++sequence_;
        records_[next_] = event;
        next_ = (next_ + 1) % Capacity;
        if (size_ < Capacity) ++size_;
    }
    uint8_t size() const { return size_; }
    const GameEvent* recent(uint8_t offset = 0) const {
        return offset < size_ ? &records_[(next_ + Capacity - 1 - offset) % Capacity] : nullptr;
    }
private:
    GameEvent records_[Capacity]{};
    uint32_t sequence_ = 0;
    uint8_t size_ = 0, next_ = 0;
};
}
