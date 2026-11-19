#include "WioCloud.h"
#include "Config.h"
#include <rpcWiFi.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <Seeed_FS.h>
#include "SD/Seeed_SD.h"
#include <string.h>
namespace echo {
namespace {
StaticJsonDocument<2048> reply;
char requestBody[1024], responseBody[2048];
bool readLine(WiFiClientSecure &client, char *out, size_t cap, uint32_t start) {
    size_t n = 0;
    while (millis() - start < 5000) {
        if (client.available()) {
            int c = client.read();
            if (c == '\n') {
                out[n] = 0;
                return true;
            }
            if (c != '\r') {
                if (n + 1 >= cap)
                    return false;
                out[n++] = c;
            }
        } else if (!client.connected())
            return false;
        else
            delay(1);
    }
    return false;
}
} // namespace
bool WioCloud::configure() {
    if (!store_.available)
        return false;
    File f = SD.open("/echo-cloud.json", FILE_READ);
    if (!f || f.size() > 2048)
        return false;
    reply.clear();
    auto err = deserializeJson(reply, f);
    f.close();
    if (err)
        return false;
    const char *ssid = reply["ssid"] | "";
    const char *pass = reply["password"] | "";
    const char *host = reply["host"] | "";
    if (!*ssid || strlen(ssid) > 32 || strlen(pass) > 64 || !*host || strlen(host) > 127)
        return false;
    // Host only, never a URL, path, header, IP-literal bypass or redirect target.
    for (const char *p = host; *p; ++p)
        if (!isalnum(*p) && *p != '.' && *p != '-')
            return false;
    strcpy(ssid_, ssid);
    strcpy(password_, pass);
    strcpy(host_, host);
    f = SD.open("/echo-ca.pem", FILE_READ);
    if (!f || f.size() >= sizeof(ca_))
        return false;
    size_t n = f.read(reinterpret_cast<uint8_t *>(ca_), sizeof(ca_) - 1);
    f.close();
    ca_[n] = 0;
    if (!strstr(ca_, "-----BEGIN CERTIFICATE-----"))
        return false;
    configured_ = true;
    return true;
}
bool WioCloud::connectWifi() {
    if (!configured_ && !configure())
        return false;
    if (WiFi.status() == WL_CONNECTED)
        return true;
    state_ = NetworkState::Connecting;
    if (!started_) {
        WiFi.mode(WIFI_STA);
        WiFi.begin(ssid_, password_);
        started_ = true;
    } else
        WiFi.reconnect();
    return false;
}
bool WioCloud::post(const char *path, const char *body, bool authenticated) {
    lastStatus = 0;
    reply.clear();
    if (!connectWifi()) {
        state_ = NetworkState::Offline;
        return false;
    }
    if (authenticated && !store_.value.token[0])
        return false;
    WiFiClientSecure client;
    client.setCACert(ca_);
    client.setHandshakeTimeout(5);
    if (!client.connect(host_, 443, 5000)) {
        state_ = NetworkState::Offline;
        return false;
    }
    client.print("POST ");
    client.print(path);
    client.print(" HTTP/1.0\r\nHost: ");
    client.print(host_);
    client.print("\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: ");
    client.print(strlen(body));
    if (authenticated) {
        client.print("\r\nAuthorization: Bearer ");
        client.print(store_.value.token);
    }
    client.print("\r\n\r\n");
    client.print(body);
    char line[256];
    uint32_t began = millis();
    if (!readLine(client, line, sizeof(line), began)) {
        client.stop();
        return false;
    }
    if (sscanf(line, "HTTP/%*s %d", &lastStatus) != 1) {
        client.stop();
        return false;
    }
    int length = -1;
    unsigned total = 0;
    while (readLine(client, line, sizeof(line), began)) {
        total += strlen(line);
        if (total > 4096) {
            client.stop();
            return false;
        }
        if (!line[0])
            break;
        if (!strncasecmp(line, "Content-Length:", 15))
            length = atoi(line + 15);
        if (!strncasecmp(line, "Transfer-Encoding:", 18)) {
            client.stop();
            return false;
        }
    }
    if (length < 0 || length >= int(sizeof(responseBody))) {
        client.stop();
        return false;
    }
    int got = 0;
    while (got < length && millis() - began < 5000) {
        if (client.available())
            responseBody[got++] = client.read();
        else if (!client.connected())
            break;
        else
            delay(1);
    }
    client.stop();
    responseBody[got] = 0;
    if (got != length || deserializeJson(reply, responseBody))
        return false;
    if (lastStatus != 200) {
        state_ = NetworkState::Offline;
        return false;
    }
    state_ = NetworkState::Online;
    return true;
}
bool WioCloud::pair(const char *code) {
    if (!code || strlen(code) != 12 || !store_.healthy)
        return false;
    for (const char *c = code; *c; ++c)
        if (!isxdigit(*c))
            return false;
    snprintf(requestBody, sizeof(requestBody),
             "{\"code\":\"%s\",\"device_id\":\"%s\",\"name\":\"Wio "
             "Terminal\",\"firmware_version\":\"%s\"}",
             code, store_.deviceId, Revision);
    if (!post("/api/device/pair", requestBody, false))
        return false;
    const char *token = reply["token"] | "";
    if (strlen(token) < 32 || strlen(token) >= sizeof(store_.value.token))
        return false;
    strcpy(store_.value.token, token);
    return store_.save();
}
bool WioCloud::heartbeat(CloudSnapshot &snapshot) {
    snprintf(requestBody, sizeof(requestBody),
             "{\"pending_events\":%u,\"firmware_version\":\"%s\"}", store_.value.count, Revision);
    if (!post("/api/device/heartbeat", requestBody, true))
        return false;
    snapshot.affection = reply["affection"]["affection_points"] | 0;
    strlcpy(snapshot.relationship, reply["affection"]["relationship_level"] | "",
            sizeof(snapshot.relationship));
    return true;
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
        if (!post("/api/device/lightbound", requestBody, true) || !reply["success"].as<bool>() ||
            strcmp(reply["event_id"] | "", eventId))
            return false;
        return store_.acknowledge();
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
    if (!post("/api/device/events", requestBody, true) || !reply["success"].as<bool>() ||
        strcmp(reply["event_id"] | "", eventId))
        return false;
    return store_.acknowledge();
}
bool WioCloud::sync(CloudSnapshot &snapshot) {
    if (!heartbeat(snapshot))
        return false;
    return upload();
}
void WioCloud::tick(uint32_t now, bool idle) {
    if (!idle || !store_.value.token[0] || now - lastAttempt_ < 30000)
        return;
    lastAttempt_ = now;
    CloudSnapshot snapshot{};
    sync(snapshot);
}
} // namespace echo
