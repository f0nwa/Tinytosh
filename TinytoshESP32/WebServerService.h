#ifndef WEB_SERVER_SERVICE_H
#define WEB_SERVER_SERVICE_H

#include <WebServer.h>
#include "OtaTransfer.h"
#include "PanelTransfer.h"
#include "structs.h"

typedef void (*ConfigSaveCallback)();

// Только чтение панели. Обработчики OTA и изменения конфигурации используют WebServer.
class PanelServer : public WebServer {
public:
    PanelServer(int port, void (*serviceUi)()) : WebServer(port), serviceUi(serviceUi) {}
    void (*const serviceUi)();
    void handleClient() override;
    uint32_t now() const { return millis(); }
    void idle() { delay(1); }
    void disconnect();
    int writeSome(const char* data, size_t size);

    bool beginPanel(PanelTransfer& tx, const char* mime, size_t size);
    bool chunkedResponse() const { return panelChunked; }
    void sendPanel(const char* mime, const char* data, size_t size);
    void sendPanel(const char* mime, const String& body) {
        sendPanel(mime, body.c_str(), body.length());
    }

private:
    bool panelChunked = false;
};

class WebServerService {
public:
    WebServerService(int port, ConfigSaveCallback callback, void (*serviceUi)());
    void begin();
    void handleClient();
    void setAppState(AppState* appState);
    
    void handleRoot();
    void handleStyleCss();
    void handleI18nScript();
    void handleAppScript();
    void handleLang();
    void handleOtaCheck();
    void handleOtaGithub();
    void handleOtaUploadChunk();
    void handleOtaUploadDone();
    void handleOtaRollback();
    void handleConfigExport();
    void handleConfigImport();
    void handleSave();
    void handleUpdate();
    void handleStatus();
    void handleDiagnostics();
    void handlePcStats();
    void handleUsbReconnect();
    
private:
    static const unsigned long PC_DATA_TIMEOUT_MS = 10000;
    static const int HTTP_OK = 200;
    static const int HTTP_REDIRECT = 302;
    static const int HTTP_BAD_REQUEST = 400;
    static const int HTTP_FORBIDDEN = 403;
    static constexpr const char* LOCAL_DOMAIN_NAME = "tinytosh";

    void startOtaUpload(size_t expectedSize, bool allowUnknownSize);
    void writeOtaUpload(uint8_t* data, size_t bytes);
    void finishOtaUploadInput();
    void failOtaUpload(const char* error);
    void sendOtaError(int status, const String& error, bool includeVersion = false);
    void finishOtaAndReboot();

    PanelServer server;
    ConfigSaveCallback saveCallback;
    
    AppState* state;
    OtaTransfer otaUpload;
    unsigned long otaUploadStarted = 0;
    const char* otaUploadError = nullptr;
    bool otaErrorSent = false;
};

#endif
