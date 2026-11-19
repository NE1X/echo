#pragma once
#include "CloudClient.h"
#include "ProgressStore.h"
namespace echo {
// Network work is admitted only by the application while outside all game screens.
class WioCloud final : public CloudClient {
  public:
    explicit WioCloud(ProgressStore &store) : store_(store) {}
    bool configure();
    bool pair(const char *code);
    void tick(uint32_t now, bool idle);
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
    bool configured_ = false, started_ = false;
    uint32_t lastAttempt_ = 0;
    char ssid_[33]{}, password_[65]{}, host_[128]{}, ca_[4096]{};
    bool heartbeat(CloudSnapshot &snapshot);
    bool upload();
    bool post(const char *path, const char *body, bool authenticated);
};
} // namespace echo
