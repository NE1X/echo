#include "CloudProtocol.h"
#include "EchoCore.h"
#include "RenderHealth.h"
#include <cassert>
#include <string>

using namespace echo;

static CloudError config(const char *data, CloudConfig &out) {
    StaticJsonDocument<512> doc;
    if (deserializeJson(doc, data))
        return CloudError::Config;
    return parseCloudConfig(doc.as<JsonVariantConst>(), out);
}

struct FixtureFile {
    explicit FixtureFile(const char *content) : data(content) {}
    const char *data;
    size_t offset = 0;
    explicit operator bool() const {
        return data != nullptr;
    }
    size_t size() const {
        return strlen(data);
    }
    void close() {}
    int read() {
        return offset < size() ? static_cast<unsigned char>(data[offset++]) : -1;
    }
    size_t readBytes(char *buffer, size_t count) {
        return read(reinterpret_cast<uint8_t *>(buffer), count);
    }
    size_t read(uint8_t *buffer, size_t count) {
        size_t available = size() - offset;
        if (count > available)
            count = available;
        memcpy(buffer, data + offset, count);
        offset += count;
        return count;
    }
};

int main() {
    CloudConfig cfg;
    assert(config(R"({"host":"oloawa.top","port":2002,"ssid":"fixture","password":"fixture-pass"})",
                  cfg) == CloudError::None);
    char authority[134];
    formatAuthority(cfg, authority, sizeof(authority));
    assert(cfg.port == 2002 && std::string(authority) == "oloawa.top:2002");
    assert(config(R"({"host":"test.example","ssid":"fixture","password":"fixture-pass"})", cfg) ==
           CloudError::None);
    formatAuthority(cfg, authority, sizeof(authority));
    assert(cfg.port == 443 && std::string(authority) == "test.example");
    for (auto port : {"0", "65536", "-1", "443.5", "true", "null", "\"443\""}) {
        auto input =
            std::string(
                R"({"host":"test.example","ssid":"fixture","password":"fixture-pass","port":)") +
            port + "}";
        assert(config(input.c_str(), cfg) == CloudError::Config);
    }
    for (auto host : {"foo/path", "x:2002", "bad..name", "-bad.test", "a-.test", "127.0.0.1",
                      "a\r\nHost: evil"})
        assert(!dnsHost(host));
    assert(config(R"({"host":"test.example","ssid":"fixture"})", cfg) ==
           CloudError::MissingPassword);
    assert(config(R"({"host":"test.example","ssid":"fi\u0000xture","password":"fixture-pass"})",
                  cfg) == CloudError::Config);

    StaticJsonDocument<512> json;
    FixtureFile absent(nullptr), badJson("{");
    assert(readCloudConfig(absent, json, cfg) == CloudError::NoConfig);
    assert(readCloudConfig(badJson, json, cfg) == CloudError::Config);
    FixtureFile fromSd(
        R"({"host":"test.example","port":2002,"ssid":"fixture","password":"fixture-pass"})");
    assert(readCloudConfig(fromSd, json, cfg) == CloudError::None && cfg.port == 2002);
    char pem[128];
    size_t length;
    FixtureFile badPem("-----BEGIN CERTIFICATE-----\ntruncated");
    assert(readCaPem(absent, pem, sizeof(pem), length) == CloudError::NoCa);
    assert(readCaPem(badPem, pem, sizeof(pem), length) == CloudError::BadCa);

    int status;
    char body[32];
    size_t used = 0;
    auto parse = [&](const std::string &wire, int ended = -1) {
        size_t i = 0;
        auto read = [&]() {
            return i < wire.size() ? int(static_cast<unsigned char>(wire[i++])) : ended;
        };
        HttpReply<decltype(read)> response(read);
        status = 0;
        return response.parse(status, body, sizeof(body), used);
    };
    assert(parse("HTTP/1.0 200 OK\r\nContent-Length: 2\r\n\r\n{}") == CloudError::None);
    assert(used == 2 && std::string(body) == "{}");
    assert(parse("HTTP/1.1 200 OK\r\nTransfer-Encoding: "
                 "Chunked\r\n\r\n1;junk=1\r\n{\r\n1\r\n}\r\n0\r\n\r\n") == CloudError::None);
    assert(used == 2 && std::string(body) == "{}");
    assert(parse("HTTP/1.0 200 OK\r\n\r\n{}") == CloudError::None);
    assert(parse("HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n{") == CloudError::Disconnected);
    assert(parse("HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n{", -2) == CloudError::Timeout);
    assert(parse("HTTP/1.1 200 OK\r\nContent-Length: 90\r\n\r\n") == CloudError::TooLarge);
    assert(parse("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nContent-Length: 2\r\n\r\n{}") ==
           CloudError::Protocol);
    assert(parse("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n20\r\n") ==
           CloudError::TooLarge);
    for (int code : {400, 401, 404, 426, 429, 500}) {
        assert(parse("HTTP/1.1 " + std::to_string(code) + " Error\r\n\r\n") == CloudError::Http &&
               status == code);
    }
    char token[64] = "old_test_token_0123456789_abcdefghi";
    const char *replacement = "new_test_token_0123456789_abcdefghi";
    assert(!saveNewToken(token, replacement, []() { return false; }));
    assert(std::string(token) == "old_test_token_0123456789_abcdefghi");
    assert(saveNewToken(token, replacement, []() { return true; }) &&
           std::string(token) == replacement);
    assert(!saveNewToken(token, "short", []() {
        assert(false);
        return true;
    }));

    RenderHealth health;
    health.record(100, 51000);
    assert(health.mode() == RenderMode::Normal && health.interval() == 125);
    health.record(200, 11000);
    assert(health.mode() == RenderMode::Normal && health.interval() == 75);
    for (uint32_t now = 300; now <= 500; now += 100)
        health.record(now, 51000);
    assert(health.lightweight() && health.fault() == RenderFault::Slow);
    health.prepare(2999);
    assert(health.lightweight());
    health.prepare(3000);
    assert(health.mode() == RenderMode::Recovery);
    for (uint32_t now = 3000; now < 3400; now += 100)
        health.record(now, 10000);
    assert(health.mode() == RenderMode::Normal && health.fault() == RenderFault::None);
    health.degrade(3500, RenderFault::Geometry);
    health.prepare(6100);
    assert(health.mode() == RenderMode::Recovery);
    health.degrade(0, RenderFault::Allocation);
    health.prepare(10000);
    assert(health.lightweight() && health.fault() == RenderFault::Allocation);

    Pet pet;
    pet.reactToShake(ShakeLevel::Shake, 2000);
    assert(pet.mood() == Mood::Curious && std::string(pet.shakeMessage(2000)) == "Hmm?");
    pet.reactToShake(ShakeLevel::Angry, 3000);
    assert(pet.mood() == Mood::Angry);
    puts("PASS: JSON/HTTPS authority, bounded HTTP framing and failures, token rollback, render "
         "recovery, curiosity.");
}
