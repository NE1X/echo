#pragma once
#include "CloudClient.h"
#include "ProgressStore.h"
#include "CloudProtocol.h"
namespace echo {
// Network work is admitted only by the application while outside all game screens.
class WioCloud final : public CloudClient {
  public:
    explicit WioCloud(ProgressStore &store) : store_(store) {}
    bool configure();
    bool pair(const char *code);
    bool testServer();
    bool refreshWifi();
    void printStatus() const;
    const char *wifiLabel() const;
    const char *serverLabel() const;
    const char *pairLabel() const;
    const char *resultLabel() const;
    bool heartbeatRecent(uint32_t now) const;
    NetworkState state() const override {
        return state_;
    }
    bool connectWifi() override;
    bool authenticate(const DeviceIdentity &) override {
        return store_.value.token[0] != 0;
    }
    bool sync(CloudSnapshot &) override;
    bool fetchReply(AiReply &) override {
        return false;
    }
    bool uploadGame(const GameEvent &event) override {
        return store_.recordLightbound(event);
    }
    int lastStatus = 0;

  private:
    ProgressStore &store_;
    NetworkState state_ = NetworkState::Offline;
    bool configured_ = false, triedWifi_ = false, associated_ = false, joining_ = false;
    bool https_ = false, beat_ = false, synced_ = false;
    uint32_t lastWifiAttempt_ = 0, heartbeatAt_ = 0, retryAfter_ = 0;
    int radioStatus_ = -1, tlsCode_ = 0;
    int32_t rssi_ = 0;
    char ip_[16]{}, ca_[4096]{};
    CloudConfig config_;
    bool rootsLoaded_ = false;
    CloudSnapshot snapshot_{};
    CloudError error_ = CloudError::None;
    bool requireWifi();
    bool loadRoots();
    bool acknowledge(const char *eventId);
    bool fail(CloudError error) {
        error_ = error;
        return false;
    }
    bool heartbeat(CloudSnapshot &snapshot);
    bool upload();
    bool post(const char *path, const char *body, bool authenticated);
};
} // namespace echo
