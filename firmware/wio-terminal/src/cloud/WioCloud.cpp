#include "WioCloud.h"
#include "Config.h"
#include <rpcWiFi.h>
#include <WiFiClientSecure.h>
#include <mbedtls/x509_crt.h>
#include <atomic>
#include <Seeed_FS.h>
#include "SD/Seeed_SD.h"
#include <string.h>
namespace echo {
namespace {
StaticJsonDocument<2048> reply;
char requestBody[1024], responseBody[2048];
std::atomic<uint8_t> disconnectReason{0};
void stationDisconnected(system_event_id_t, system_event_info_t info) {
    disconnectReason.store(info.disconnected.reason, std::memory_order_relaxed);
}
// mbedTLS error codes returned by the pinned eRPC TLS library.
constexpr int RtlTcpFailed = -0x0044, RtlTlsTimeout = -0x6800;

class VerifiedClient : public WiFiClientSecure {
  public:
    bool verifyName(const char *host) {
        return sslclient && verify_ssl_dn(sslclient, host);
    }
};
constexpr const char *Errors[] = {"OK",
                                  "NO_SD",
                                  "MISSING_echo-cloud.json",
                                  "INVALID_CONFIG",
                                  "MISSING_WIFI_PASSWORD",
                                  "MISSING_echo-ca.pem",
                                  "INVALID_ROOT_CA",
                                  "RADIO_INIT_CHECK_ERPC",
                                  "CONNECTING",
                                  "SSID_NOT_FOUND",
                                  "WIFI_AUTH_OR_ASSOC_CHECK_PASSWORD",
                                  "WIFI_IP_TIMEOUT",
                                  "WIFI_DISCONNECTED",
                                  "RETRY_LATER",
                                  "DNS_FAILED",
                                  "TCP_FAILED",
                                  "CERTIFICATE_FAILED",
                                  "TLS_OR_RADIO_FAILED",
                                  "REQUEST_TIMEOUT",
                                  "CONNECTION_CLOSED",
                                  "BAD_HTTP",
                                  "RESPONSE_TOO_LARGE",
                                  "HTTP",
                                  "BAD_JSON",
                                  "BAD_RESPONSE",
                                  "NOT_PAIRED",
                                  "INVALID_PAIR_CODE",
                                  "PAIR_CODE_CONSUMED_SD_SAVE_FAILED",
                                  "QUEUE_SAVE_FAILED"};
} // namespace

bool WioCloud::configure() {
    if (!store_.available)
        return fail(CloudError::NoCard);
    File f = SD.open("/echo-cloud.json", FILE_READ);
    auto configError = readCloudConfig(f, reply, config_);
    if (configError != CloudError::None)
        return fail(configError);
    configured_ = true;
    error_ = CloudError::None;
    return true;
}

bool WioCloud::loadRoots() {
    if (rootsLoaded_)
        return true;
    File f = SD.open("/echo-ca.pem", FILE_READ);
    size_t n = 0;
    auto status = readCaPem(f, ca_, sizeof(ca_), n);
    if (status != CloudError::None)
        return fail(status);
    mbedtls_x509_crt roots;
    mbedtls_x509_crt_init(&roots);
    int parsed =
        mbedtls_x509_crt_parse(&roots, reinterpret_cast<const unsigned char *>(ca_), n + 1);
    bool isCa = parsed == 0 && roots.ca_istrue;
    for (auto *root = roots.next; root; root = root->next)
        isCa = isCa && root->ca_istrue;
    mbedtls_x509_crt_free(&roots);
    if (!isCa)
        return fail(CloudError::BadCa);
    rootsLoaded_ = true;
    return true;
}

bool WioCloud::refreshWifi() {
    if (!triedWifi_)
        return false; // status is cached until a user starts the radio
    radioStatus_ = WiFi.status();
    associated_ = false;
    ip_[0] = 0;
    if (radioStatus_ == WL_CONNECTED) {
        auto ip = WiFi.localIP();
        if (ip[0] || ip[1] || ip[2] || ip[3]) {
            associated_ = true;
            joining_ = false;
            rssi_ = WiFi.RSSI();
            snprintf(ip_, sizeof(ip_), "%u.%u.%u.%u", unsigned(ip[0]), unsigned(ip[1]),
                     unsigned(ip[2]), unsigned(ip[3]));
            if (error_ == CloudError::Joining || error_ == CloudError::Offline ||
                error_ == CloudError::WifiTimeout || error_ == CloudError::WifiAuth ||
                error_ == CloudError::NoSsid || error_ == CloudError::Radio)
                error_ = CloudError::None;
            if (state_ == NetworkState::Connecting)
                state_ = NetworkState::Offline;
            return true;
        }
    }
    https_ = false;
    beat_ = false;
    state_ = joining_ ? NetworkState::Connecting : NetworkState::Offline;
    if (radioStatus_ == WL_NO_SSID_AVAIL) {
        joining_ = false;
        return fail(CloudError::NoSsid);
    }
    auto reason = disconnectReason.load(std::memory_order_relaxed);
    if (radioStatus_ == WL_CONNECT_FAILED || reason == WIFI_REASON_AUTH_FAIL ||
        reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT) {
        joining_ = false;
        state_ = NetworkState::Offline;
        return fail(CloudError::WifiAuth);
    }
    if (radioStatus_ == WL_NO_SHIELD) {
        joining_ = false;
        return fail(CloudError::Radio);
    }
    if (joining_ && millis() - lastWifiAttempt_ < 12000)
        return fail(CloudError::Joining);
    if (joining_) {
        joining_ = false;
        state_ = NetworkState::Offline;
        return fail(CloudError::WifiTimeout);
    }
    return fail(CloudError::Offline);
}

bool WioCloud::connectWifi() {
    lastStatus = 0;
    tlsCode_ = 0;
    if (!configured_ && !configure())
        return false;
    if (refreshWifi())
        return true;
    if (triedWifi_ && millis() - lastWifiAttempt_ < 12000) {
        if (joining_)
            return fail(CloudError::Joining);
        return false;
    }
    if (!triedWifi_)
        WiFi.onEvent(stationDisconnected, SYSTEM_EVENT_STA_DISCONNECTED);
    disconnectReason.store(0, std::memory_order_relaxed);
    triedWifi_ = true;
    joining_ = true;
    lastWifiAttempt_ = millis();
    state_ = NetworkState::Connecting;
    if (!WiFi.mode(WIFI_STA)) {
        joining_ = false;
        state_ = NetworkState::Offline;
        return fail(CloudError::Radio);
    }
    radioStatus_ = WiFi.begin(config_.ssid, config_.password);
    if (radioStatus_ == WL_CONNECT_FAILED) {
        refreshWifi();
        joining_ = false;
        state_ = NetworkState::Offline;
        if (associated_)
            return true;
        return fail(CloudError::WifiAuth);
    }
    return refreshWifi();
}

bool WioCloud::requireWifi() {
    if (!configured_ && !configure())
        return false;
    if (!triedWifi_)
        return fail(CloudError::Offline);
    return refreshWifi();
}

bool WioCloud::post(const char *path, const char *body, bool authenticated) {
    if (retryAfter_ && static_cast<int32_t>(millis() - retryAfter_) < 0)
        return fail(CloudError::Backoff);
    retryAfter_ = 0;
    lastStatus = 0;
    tlsCode_ = 0;
    https_ = false;
    state_ = NetworkState::Offline;
    reply.clear();
    if (!requireWifi())
        return false;
    if (authenticated && !validToken(store_.value.token))
        return fail(CloudError::Unpaired);
    if (!loadRoots())
        return false;
    IPAddress resolved;
    if (!WiFi.hostByName(config_.host, resolved) ||
        !(resolved[0] || resolved[1] || resolved[2] || resolved[3]))
        return fail(CloudError::Dns);
    VerifiedClient client;
    client.setCACert(ca_);
    // The timeout overload initializes the TLS context before setting its timeout.
    if (!client.connect(config_.host, config_.port, 5000)) {
        char ignored[1]{};
        tlsCode_ = client.lastError(ignored, sizeof(ignored));
        if (tlsCode_ == RtlTcpFailed)
            return fail(CloudError::Tcp);
        if (tlsCode_ == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED)
            return fail(CloudError::Certificate);
        if (tlsCode_ == RtlTlsTimeout)
            return fail(CloudError::Timeout);
        return fail(CloudError::Tls);
    }
    if (!client.verifyName(config_.host)) {
        client.stop();
        return fail(CloudError::Certificate);
    }
    https_ = true;
    state_ = NetworkState::Online;
    char authority[134];
    formatAuthority(config_, authority, sizeof(authority));
    char headers[360];
    int n = snprintf(headers, sizeof(headers),
                     "POST %s HTTP/1.1\r\nHost: %s\r\nContent-Type: "
                     "application/json\r\nConnection: close\r\nContent-Length: %u\r\n%s%s%s\r\n",
                     path, authority, unsigned(strlen(body)),
                     authenticated ? "Authorization: Bearer " : "",
                     authenticated ? store_.value.token : "", authenticated ? "\r\n" : "");
    if (n < 0 || size_t(n) >= sizeof(headers) ||
        client.write(reinterpret_cast<const uint8_t *>(headers), n) != size_t(n) ||
        client.write(reinterpret_cast<const uint8_t *>(body), strlen(body)) != strlen(body)) {
        client.stop();
        return fail(CloudError::Disconnected);
    }
    uint32_t started = millis();
    auto read = [&]() {
        while (millis() - started < 5000) {
            if (client.available()) {
                int c = client.read();
                if (c >= 0)
                    return c;
            } else if (!client.connected())
                return -1;
            delay(1);
        }
        return -2;
    };
    HttpReply<decltype(read)> response(read);
    size_t length = 0;
    auto status = response.parse(lastStatus, responseBody, sizeof(responseBody), length);
    client.stop();
    if (lastStatus == 429)
        retryAfter_ = millis() + 30000;
    if (status != CloudError::None)
        return fail(status);
    if (deserializeJson(reply, responseBody, length) || !reply.is<JsonObject>())
        return fail(CloudError::Json);
    error_ = CloudError::None;
    return true;
}

bool WioCloud::testServer() {
    bool ok = post("/api/device/heartbeat", "{}", false);
    // This deliberately unauthenticated request cannot update a device.
    if (!ok && error_ == CloudError::Http && lastStatus == 401) {
        error_ = CloudError::None;
        return true;
    }
    return ok ? fail(CloudError::BadReply) : false;
}
bool WioCloud::pair(const char *code) {
    lastStatus = 0;
    if (!store_.available)
        return fail(CloudError::NoCard);
    if (!code || strlen(code) != 12)
        return fail(CloudError::PairCode);
    for (const char *c = code; *c; ++c)
        if (!isxdigit(static_cast<unsigned char>(*c)))
            return fail(CloudError::PairCode);
    snprintf(requestBody, sizeof(requestBody),
             "{\"code\":\"%s\",\"device_id\":\"%s\",\"name\":\"Wio "
             "Terminal\",\"firmware_version\":\"%s\"}",
             code, store_.deviceId, Revision);
    if (!post("/api/device/pair", requestBody, false))
        return false;
    const char *token = reply["token"] | "";
    bool matches = !strcmp(reply["device_id"] | "", store_.deviceId);
    if (!matches || !validToken(token)) {
        reply.clear();
        memset(responseBody, 0, sizeof(responseBody));
        return fail(CloudError::BadReply);
    }
    bool saved = saveNewToken(store_.value.token, token, [&]() { return store_.save(); });
    reply.clear();
    memset(responseBody, 0, sizeof(responseBody));
    beat_ = synced_ = false;
    if (!saved)
        return fail(CloudError::PairSave);
    return true;
}
bool WioCloud::heartbeat(CloudSnapshot &snapshot) {
    snprintf(requestBody, sizeof(requestBody),
             "{\"pending_events\":%u,\"firmware_version\":\"%s\"}", store_.value.count, Revision);
    if (!post("/api/device/heartbeat", requestBody, true))
        return false;
    if (reply["success"] != true || !reply["affection"]["affection_points"].is<uint32_t>() ||
        !reply["affection"]["relationship_level"].is<const char *>())
        return fail(CloudError::BadReply);
    heartbeatAt_ = millis();
    beat_ = true;
    snapshot.affection = reply["affection"]["affection_points"] | 0;
    strlcpy(snapshot.relationship, reply["affection"]["relationship_level"] | "",
            sizeof(snapshot.relationship));
    snapshot_ = snapshot;
    return true;
}
bool WioCloud::acknowledge(const char *eventId) {
    if (reply["success"] != true || strcmp(reply["event_id"] | "", eventId))
        return fail(CloudError::BadReply);
    return store_.acknowledge() || fail(CloudError::QueueSave);
}
bool WioCloud::upload() {
    if (!store_.value.count)
        return true;
    const auto &e = store_.value.events[0];
    char eventId[100], campaign[100];
    snprintf(eventId, sizeof(eventId), "%s-%08lx-%lu", store_.deviceId,
             (unsigned long)store_.value.epoch, (unsigned long)e.sequence);
    if (e.lightbound) {
        snprintf(requestBody, sizeof(requestBody),
                 "{\"event_id\":\"%s\",\"event_type\":\"game_completed\",\"game_id\":"
                 "\"LIGHTBOUND\",\"result\":\"%s\",\"duration_ms\":%lu,\"actions\":{\"shadow_gate_"
                 "used\":%s,\"movement_count\":%lu}}",
                 eventId, e.result == Result::Won ? "WIN" : "ABANDON",
                 (unsigned long)e.stats.durationMs, e.gates ? "true" : "false",
                 (unsigned long)e.stats.instructions);
        if (!post("/api/device/lightbound", requestBody, true))
            return false;
        return acknowledge(eventId);
    }
    snprintf(campaign, sizeof(campaign), "%s-%08lx-run-%lu", store_.deviceId,
             (unsigned long)store_.value.epoch, (unsigned long)e.campaign);
    snprintf(
        requestBody, sizeof(requestBody),
        "{\"event_id\":\"%s\",\"campaign_id\":\"%s\",\"game_id\":\"GRAVITY_SHIFT\",\"level_id\":%u,"
        "\"status\":\"COMPLETE\",\"instructions\":%lu,\"moved_cells\":%lu,\"cores\":%u,\"hazards\":"
        "%lu,\"duration_ms\":%lu,\"rating\":%u,\"completed_at\":null,\"firmware_version\":\"%s\"}",
        eventId, campaign, e.level + 1, (unsigned long)e.stats.instructions,
        (unsigned long)e.stats.cells, GravityLevels[e.level].cores, (unsigned long)e.stats.hazards,
        (unsigned long)e.stats.durationMs, e.rating, Revision);
    if (!post("/api/device/events", requestBody, true))
        return false;
    return acknowledge(eventId);
}
bool WioCloud::sync(CloudSnapshot &snapshot) {
    synced_ = false;
    if (!heartbeat(snapshot))
        return false;
    synced_ = upload();
    return synced_;
}

bool WioCloud::heartbeatRecent(uint32_t now) const {
    return beat_ && now - heartbeatAt_ < 90000;
}
const char *WioCloud::wifiLabel() const {
    return associated_ ? "WI-FI CONNECTED" : joining_ ? "WIFI CONNECTING" : "WI-FI OFFLINE";
}
const char *WioCloud::serverLabel() const {
    return https_ ? "SERVER CONNECTED" : "SERVER NOT CHECKED";
}
const char *WioCloud::pairLabel() const {
    return store_.value.token[0] ? "TOKEN SAVED" : "PAIR DEVICE";
}
const char *WioCloud::resultLabel() const {
    switch (error_) {
    case CloudError::None:
        return synced_ ? "SYNC COMPLETE" : "IDLE";
    case CloudError::Joining:
        return "WIFI CONNECTING";
    case CloudError::Certificate:
    case CloudError::BadCa:
        return "CERTIFICATE ERROR";
    case CloudError::Timeout:
    case CloudError::WifiTimeout:
        return "NETWORK TIMEOUT";
    case CloudError::PairSave:
        return "PAIRING FAILED / SD";
    default:
        return Errors[static_cast<unsigned>(error_)];
    }
}
void WioCloud::printStatus() const {
    Serial.print(wifiLabel());
    Serial.print(" IP=");
    Serial.print(associated_ ? ip_ : "-");
    if (associated_) {
        Serial.print(" RSSI=");
        Serial.print(rssi_);
        Serial.print(" dBm");
    }
    Serial.print(" radio=");
    Serial.print(radioStatus_);
    Serial.print(" reason=");
    Serial.println(disconnectReason.load(std::memory_order_relaxed));
    Serial.print("Target HTTPS: ");
    Serial.print(config_.host[0] ? config_.host : "-");
    Serial.print(':');
    Serial.println(config_.port);
    Serial.print(serverLabel());
    Serial.print(" | ");
    Serial.println(pairLabel());
    Serial.print("heartbeat within 90s: ");
    Serial.println(heartbeatRecent(millis()) ? "yes" : "no");
    if (beat_) {
        Serial.print("affection=");
        Serial.print(snapshot_.affection);
        Serial.print(" relationship=");
        Serial.println(snapshot_.relationship);
    }
    Serial.print("queue=");
    Serial.print(store_.value.count);
    Serial.print(" diag=");
    Serial.print(Errors[static_cast<unsigned>(error_)]);
    Serial.print(" HTTP=");
    Serial.print(lastStatus);
    Serial.print(" TLS=");
    Serial.println(tlsCode_);
}
} // namespace echo
