#pragma once
#include <ArduinoJson.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

namespace echo {
enum class CloudError {
    None,
    NoCard,
    NoConfig,
    Config,
    MissingPassword,
    NoCa,
    BadCa,
    Radio,
    Joining,
    NoSsid,
    WifiAuth,
    WifiTimeout,
    Offline,
    Backoff,
    Dns,
    Tcp,
    Certificate,
    Tls,
    Timeout,
    Disconnected,
    Protocol,
    TooLarge,
    Http,
    Json,
    BadReply,
    Unpaired,
    PairCode,
    PairSave,
    QueueSave
};

inline bool dnsHost(const char *host) {
    if (!host || !*host || strlen(host) > 127)
        return false;
    unsigned label = 0;
    bool lastHyphen = false, hasLetter = false;
    for (const char *p = host;; ++p) {
        const char c = *p;
        if (!c || c == '.') {
            if (!label || lastHyphen)
                return false;
            if (!c)
                return hasLetter;
            label = 0;
            continue;
        }
        const bool letter = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        if (!letter && !(c >= '0' && c <= '9') && c != '-')
            return false;
        if ((!label && c == '-') || ++label > 63)
            return false;
        lastHyphen = c == '-';
        hasLetter |= letter;
    }
}

struct CloudConfig {
    char ssid[32]{}, password[65]{}, host[128]{};
    uint16_t port = 443;
};

inline CloudError parseCloudConfig(JsonVariantConst json, CloudConfig &config) {
    if (!json.is<JsonObjectConst>())
        return CloudError::Config;
    const auto ssid = json["ssid"].as<JsonString>();
    const auto password = json["password"].as<JsonString>();
    const auto host = json["host"].as<JsonString>();
    if (password.isNull() || !password.size())
        return CloudError::MissingPassword;
    if (ssid.isNull() || !ssid.size() || ssid.size() > 31 || password.size() < 8 ||
        password.size() > 63 || host.isNull() || !dnsHost(host.c_str()) ||
        strlen(ssid.c_str()) != ssid.size() || strlen(password.c_str()) != password.size() ||
        strlen(host.c_str()) != host.size())
        return CloudError::Config;
    const auto port = json["port"];
    if (json.containsKey("port") &&
        (!port.is<unsigned>() || !port.as<unsigned>() || port.as<unsigned>() > 65535))
        return CloudError::Config;
    strcpy(config.ssid, ssid.c_str());
    strcpy(config.password, password.c_str());
    strcpy(config.host, host.c_str());
    config.port = json.containsKey("port") ? port.as<unsigned>() : 443;
    return CloudError::None;
}

template <class File>
CloudError readCloudConfig(File &file, JsonDocument &doc, CloudConfig &config) {
    if (!file)
        return CloudError::NoConfig;
    doc.clear();
    bool parsed = file.size() <= 2048 && !deserializeJson(doc, file);
    file.close();
    auto result =
        parsed ? parseCloudConfig(doc.as<JsonVariantConst>(), config) : CloudError::Config;
    doc.clear();
    return result;
}

template <class File>
CloudError readCaPem(File &file, char *buffer, size_t capacity, size_t &length) {
    if (!file)
        return CloudError::NoCa;
    const size_t expected = file.size();
    length = expected && expected < capacity
                 ? file.read(reinterpret_cast<uint8_t *>(buffer), expected)
                 : 0;
    file.close();
    if (!length || length != expected || memchr(buffer, 0, length))
        return CloudError::BadCa;
    buffer[length] = 0;
    if (strncmp(buffer, "-----BEGIN CERTIFICATE-----", 27) ||
        !strstr(buffer, "-----END CERTIFICATE-----"))
        return CloudError::BadCa;
    return CloudError::None;
}

inline void formatAuthority(const CloudConfig &config, char *out, size_t size) {
    if (config.port == 443)
        snprintf(out, size, "%s", config.host);
    else
        snprintf(out, size, "%s:%u", config.host, unsigned(config.port));
}

inline bool validToken(const char *token) {
    const size_t n = strlen(token);
    if (n < 32 || n >= 64)
        return false;
    return strspn(token, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_") == n;
}

template <class Save> bool saveNewToken(char (&token)[64], const char *candidate, Save save) {
    if (!validToken(candidate))
        return false;
    char previous[64];
    memcpy(previous, token, sizeof(previous));
    strcpy(token, candidate);
    if (save())
        return true;
    memcpy(token, previous, sizeof(previous));
    return false;
}

// Reader returns one unsigned byte, -1 on close, or -2 on deadline.
template <class Reader> class HttpReply {
  public:
    explicit HttpReply(Reader read) : read_(read) {}

    CloudError parse(int &status, char *body, size_t cap, size_t &used) {
        char line[256];
        if (!readLine(line, sizeof(line)))
            return error_;
        if (strlen(line) < 12 || strncmp(line, "HTTP/1.", 7) ||
            (line[7] != '0' && line[7] != '1') || line[8] != ' ' ||
            line[9] < '1' || line[9] > '5' || line[10] < '0' || line[10] > '9' ||
            line[11] < '0' || line[11] > '9' || (line[12] && line[12] != ' '))
            return CloudError::Protocol;
        status = (line[9] - '0') * 100 + (line[10] - '0') * 10 + (line[11] - '0');
        size_t length = 0;
        bool hasLength = false, chunked = false;
        for (;;) {
            if (!readLine(line, sizeof(line)))
                return error_;
            if (!*line)
                break;
            if (!strncasecmp(line, "Content-Length:", 15)) {
                if (hasLength || !number(line + 15, 10, length, false))
                    return CloudError::Protocol;
                hasLength = true;
            } else if (!strncasecmp(line, "Transfer-Encoding:", 18)) {
                const char *value = line + 18;
                while (*value == ' ' || *value == '\t')
                    ++value;
                if (chunked || strcasecmp(value, "chunked"))
                    return CloudError::Protocol;
                chunked = true;
            }
        }
        if (status != 200)
            return CloudError::Http;
        if (!cap || (chunked && hasLength))
            return CloudError::Protocol;
        used = 0;
        if (chunked) {
            for (;;) {
                if (!readLine(line, sizeof(line)))
                    return error_;
                if (!number(line, 16, length, true))
                    return CloudError::Protocol;
                if (!length) {
                    do {
                        if (!readLine(line, sizeof(line)))
                            return error_;
                    } while (*line);
                    break;
                }
                if (!readBody(body, cap, used, length))
                    return error_;
                if (!readLine(line, sizeof(line)))
                    return error_;
                if (*line)
                    return CloudError::Protocol;
            }
        } else if (hasLength) {
            if (!readBody(body, cap, used, length))
                return error_;
        } else {
            int c;
            while ((c = read_()) >= 0) {
                if (used == cap - 1)
                    return CloudError::TooLarge;
                body[used++] = char(c);
            }
            if (c != -1)
                return CloudError::Timeout;
        }
        body[used] = 0;
        return CloudError::None;
    }

  private:
    Reader read_;
    size_t metadata_ = 0;
    CloudError error_ = CloudError::None;

    bool readLine(char *out, size_t cap) {
        size_t used = 0;
        bool cr = false;
        for (;;) {
            int c = read_();
            if (c < 0) {
                error_ = c == -1 ? CloudError::Disconnected : CloudError::Timeout;
                return false;
            }
            if (++metadata_ > 4096 || used >= cap) {
                error_ = CloudError::TooLarge;
                return false;
            }
            if (cr && c == '\n') {
                out[used] = 0;
                return true;
            }
            if (cr || c == 0 || c == '\n') {
                error_ = CloudError::Protocol;
                return false;
            }
            if (c == '\r')
                cr = true;
            else
                out[used++] = char(c);
        }
    }

    bool readBody(char *body, size_t cap, size_t &used, size_t count) {
        if (count > cap - 1 - used) {
            error_ = CloudError::TooLarge;
            return false;
        }
        while (count--) {
            int c = read_();
            if (c < 0) {
                error_ = c == -1 ? CloudError::Disconnected : CloudError::Timeout;
                return false;
            }
            body[used++] = char(c);
        }
        return true;
    }

    static bool number(const char *text, unsigned base, size_t &value, bool extensions) {
        while (*text == ' ' || *text == '\t')
            ++text;
        unsigned digits = 0;
        value = 0;
        for (; *text; ++text) {
            unsigned d;
            if (*text >= '0' && *text <= '9')
                d = *text - '0';
            else if (*text >= 'a' && *text <= 'f')
                d = *text - 'a' + 10;
            else if (*text >= 'A' && *text <= 'F')
                d = *text - 'A' + 10;
            else
                break;
            if (d >= base || value > (SIZE_MAX - d) / base)
                return false;
            value = value * base + d;
            ++digits;
        }
        while (*text == ' ' || *text == '\t')
            ++text;
        return digits && (!*text || (extensions && *text == ';'));
    }
};
} // namespace echo
