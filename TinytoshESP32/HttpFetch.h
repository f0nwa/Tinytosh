#pragma once

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

namespace HttpFetch {

inline int16_t& lastCodeRef() {
    static int16_t code = 0;
    return code;
}

inline void clearLastCode() { lastCodeRef() = 0; }
inline void setLastCode(int code) { lastCodeRef() = static_cast<int16_t>(code); }
inline int16_t lastCode() { return lastCodeRef(); }

// Выполняет HTTP/HTTPS GET с ограниченными таймаутами, без HTTPClient::getString()
// и освобождает TLS-соединение сразу после чтения тела (до разбора JSON).
inline int getText(const String& url, String& outPayload, size_t maxBytes = 16384,
                   uint16_t timeoutMs = 5000, uint8_t handshakeTimeoutSec = 5) {
    outPayload = "";
    clearLastCode();
    const bool isHttps = url.startsWith("https://");
    HTTPClient http;
    http.setReuse(false);
    http.useHTTP10(true);

    WiFiClientSecure secureClient;
    bool began = false;
    if (isHttps) {
        secureClient.setInsecure();
        secureClient.setHandshakeTimeout(handshakeTimeoutSec);
        began = http.begin(secureClient, url);
    } else {
        began = http.begin(url);
    }
    if (!began) {
        setLastCode(-1);
        return -1;
    }

    http.setAcceptEncoding("identity");
    http.setConnectTimeout(timeoutMs);
    http.setTimeout(timeoutMs);

    const int httpCode = http.GET();
    setLastCode(httpCode);
    if (httpCode == HTTP_CODE_OK) {
        NetworkClient* stream = http.getStreamPtr();
        const int expectedSize = http.getSize();
        if (expectedSize > 0 && static_cast<size_t>(expectedSize) <= maxBytes) {
            outPayload.reserve(static_cast<size_t>(expectedSize) + 1);
        }
        uint8_t buf[512];
        const unsigned long started = millis();
        unsigned long lastData = started;
        while (stream && outPayload.length() < maxBytes) {
            const int avail = stream->available();
            if (avail > 0) {
                size_t toRead = min(static_cast<size_t>(avail), sizeof(buf));
                if (outPayload.length() + toRead > maxBytes) {
                    toRead = maxBytes - outPayload.length();
                }
                const int n = stream->read(buf, toRead);
                if (n > 0) {
                    outPayload.concat(reinterpret_cast<const char*>(buf), n);
                    lastData = millis();
                    if (expectedSize > 0 && static_cast<int>(outPayload.length()) >= expectedSize) {
                        break;
                    }
                }
            } else {
                const unsigned long now = millis();
                if (!http.connected() || (now - lastData > 3000) || (now - started > timeoutMs + 5000UL)) {
                    break;
                }
                delay(2);
            }
        }
    }

    http.end();
    if (isHttps) secureClient.stop();
    return httpCode;
}

}  // namespace HttpFetch
