#pragma once
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <ArduinoJson.h>
#include <SD_MMC.h>
#include "web_document.h"
#include "web_scroll.h"
#include "web_bridge_settings.h"

class WebApp {
    struct Job {
        String url;
        String body;
        String certificateAuthority;
        String token;
        bool remote = false;
        bool post = false;
        bool passive = false;
        bool compact = false;
        bool close = false;
        uint32_t generation = 0;
        int scroll = 0;
        int pan = 0;
    };

    struct Result {
        uint8_t* data = nullptr;
        size_t size = 0;
        String url;
        String error;
        String type;
        String location;
        String encoding;
        int code = 0;
        bool remote = false;
        uint32_t generation = 0;
        uint32_t networkUs = 0;
        int scroll = 0;
        int pan = 0;

        ~Result() {
            heap_caps_free(data);
        }
    };

    uint32_t generation = 0;
    volatile bool transportHeld = false;
    bool releaseSent = false;
    QueueHandle_t requests = nullptr;
    QueueHandle_t replies = nullptr;
    TaskHandle_t workerTask = nullptr;
    Job* deferred = nullptr;
    static constexpr size_t maxResponseBytes = 256 * 1024;
    static constexpr int maxRedirects = 5;
    static constexpr int requestTimeoutMillis = 30000;

    static esp_err_t handleHttpEvent(esp_http_client_event_t* inputEvent) {
        auto* result = static_cast<Result*>(inputEvent->user_data);
        if (inputEvent->event_id == HTTP_EVENT_ON_HEADER) {
            if (!strcasecmp(inputEvent->header_key, "Content-Type")) {
                result->type = inputEvent->header_value;
            } else if (!strcasecmp(inputEvent->header_key, "Location")) {
                result->location = inputEvent->header_value;
            } else if (!strcasecmp(inputEvent->header_key, "Content-Encoding")) {
                result->encoding = inputEvent->header_value;
            }
        } else if (inputEvent->event_id == HTTP_EVENT_ON_DATA && result->remote) {
            if (!result->data || result->size + inputEvent->data_len > maxResponseBytes) {
                result->error = "Bridge frame exceeds limit";
                return ESP_FAIL;
            }
            memcpy(result->data + result->size, inputEvent->data, inputEvent->data_len);
            result->size = result->size + inputEvent->data_len;
            result->data[result->size] = 0;
        }
        return ESP_OK;
    }

    static String connectionError(esp_http_client_handle_t client, esp_err_t resultCode,
                                  bool bridge) {
        int tls = 0;
        int flags = 0;
        esp_err_t transport = esp_http_client_get_and_clear_last_tls_error(client, &tls, &flags);
        Serial.printf(
            "WEB_CONNECT rc=%s transport=%s tls=%d flags=%d internal=%u largest=%u psram=%u\n",
            esp_err_to_name(resultCode), esp_err_to_name(transport), tls, flags,
            unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
            unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
            unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
        String prefix;
        if (bridge) {
            prefix = "Bridge ";
        } else {
            prefix = "";
        }
        int errorMagnitude;
        if (tls < 0) {
            errorMagnitude = -tls;
        } else {
            errorMagnitude = tls;
        }
        const unsigned tlsCode = unsigned(errorMagnitude); // esp-tls captures positive magnitudes.
        if (tlsCode == 0x7F00) {
            return prefix + "TLS memory allocation failed";
        }
        if (flags || tlsCode == 0x2700 || tlsCode == 0x3000) {
            return prefix + "certificate validation failed";
        }
        if (tlsCode) {
            return prefix + "TLS error: -0x" + String(tlsCode, HEX);
        }
        return prefix + "connection failed: " + esp_err_to_name(resultCode);
    }

    static uint8_t* allocateResponseBuffer() {
        // Leave room for the terminator even when the response fills the buffer.
        return static_cast<uint8_t*>(
            heap_caps_malloc(maxResponseBytes + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    }

    // Only the network task owns this session. Keep the certificate alive for as
    // long as the HTTP client can use it, even after the job has been deleted.
    struct BridgeSession {
        esp_http_client_handle_t client = nullptr;
        String endpoint;
        String certificate;
        uint32_t lastUseMillis = 0;

        void close() {
            if (client) {
                esp_http_client_cleanup(client);
                client = nullptr;
            }
        }

        void prepare(const Job& job, Result& result) {
            if (client) {
                const uint32_t idleMillis = millis() - lastUseMillis;
                if (endpoint == job.url && certificate == job.certificateAuthority &&
                    idleMillis < 3000) {
                    return;
                }
                close();
            }

            endpoint = job.url;
            certificate = job.certificateAuthority;
            esp_http_client_config_t config{};
            config.url = endpoint.c_str();
            if (certificate.length()) {
                config.cert_pem = certificate.c_str();
            } else {
                config.crt_bundle_attach = esp_crt_bundle_attach;
            }
            config.timeout_ms = requestTimeoutMillis;
            config.disable_auto_redirect = true;
            config.keep_alive_enable = true;
            config.event_handler = handleHttpEvent;
            config.user_data = &result;
            config.buffer_size = 4096;
            config.buffer_size_tx = 2048;
            client = esp_http_client_init(&config);
        }

        void setAction(const Job& job) {
            // The previous request may have used the other representation.
            if (job.compact) {
                esp_http_client_set_header(client, "X-Interfaz-Action", job.body.c_str());
                esp_http_client_set_post_field(client, nullptr, 0);
            } else {
                esp_http_client_delete_header(client, "X-Interfaz-Action");
                esp_http_client_set_post_field(client, job.body.c_str(), job.body.length());
            }
        }

        static String readErrorMessage(const Result& result) {
            const String fallback = "HTTP " + String(result.code);
            JsonDocument detail;
            if (result.size > 4096 || deserializeJson(detail, result.data, result.size) ||
                !detail["error"].is<const char*>()) {
                return fallback;
            }
            String reason = detail["error"].as<String>();
            if (!reason.length() || reason.length() > 160) {
                return fallback;
            }
            return reason;
        }

        void checkResponse(Result& result, esp_err_t resultCode) {
            result.code = esp_http_client_get_status_code(client);
            if (resultCode != ESP_OK) {
                if (!result.error.length()) {
                    result.error = connectionError(client, resultCode, true);
                }
                return;
            }
            if (result.code < 200 || result.code >= 300) {
                result.error = readErrorMessage(result);
                return;
            }
            if (!esp_http_client_is_complete_data_received(client) && !result.error.length()) {
                result.error = "Incomplete bridge response";
            }
        }

        void perform(const Job& job, Result& result) {
            prepare(job, result);
            result.data = allocateResponseBuffer();
            if (!client || !result.data) {
                result.error = "Not enough bridge memory";
                close();
                return;
            }

            esp_http_client_set_user_data(client, &result);
            esp_http_client_set_method(client, HTTP_METHOD_POST);
            String authorization = "Bearer " + job.token;
            esp_http_client_set_header(client, "Authorization", authorization.c_str());
            esp_http_client_set_header(client, "Content-Type", "application/json");
            esp_http_client_set_header(client, "Accept-Encoding", "identity");
            setAction(job);

            esp_err_t resultCode = esp_http_client_perform(client);
            // A stale connection can fail before headers arrive. Retrying a tap
            // or a form submission could trigger the same action twice.
            if (job.passive &&
                (resultCode == ESP_ERR_HTTP_FETCH_HEADER || resultCode == ESP_ERR_HTTP_CONNECT)) {
                esp_http_client_close(client);
                result.size = 0;
                result.encoding = "";
                result.location = "";
                result.type = "";
                result.error = "";
                resultCode = esp_http_client_perform(client);
            }
            lastUseMillis = millis();
            checkResponse(result, resultCode);
            if (result.error.length()) {
                close();
            }
        }
    };

    static esp_http_client_handle_t createDirectClient(Result& result) {
        esp_http_client_config_t config{};
        config.url = result.url.c_str();
        config.timeout_ms = requestTimeoutMillis;
        config.disable_auto_redirect = true;
        config.event_handler = handleHttpEvent;
        config.user_data = &result;
        config.buffer_size = 2048;
        config.buffer_size_tx = 2048;
        config.crt_bundle_attach = esp_crt_bundle_attach;
        return esp_http_client_init(&config);
    }

    static esp_err_t sendDirectRequest(esp_http_client_handle_t client, const Job& job) {
        esp_http_client_set_header(client, "User-Agent",
                                   "InterfazWeb/0.1 (ESP32-S3; text browser)");
        esp_http_client_set_header(client, "Accept-Encoding", "identity");
        esp_http_client_set_header(client, "Accept", "text/html,text/plain;q=0.9");
        if (!job.post) {
            return esp_http_client_open(client, 0);
        }

        esp_http_client_set_method(client, HTTP_METHOD_POST);
        esp_http_client_set_header(client, "Content-Type", "application/x-www-form-urlencoded");
        esp_err_t resultCode = esp_http_client_open(client, job.body.length());
        if (resultCode != ESP_OK) {
            return resultCode;
        }

        size_t bytesSent = 0;
        while (bytesSent < job.body.length()) {
            int bytesWritten = esp_http_client_write(client, job.body.c_str() + bytesSent,
                                                     job.body.length() - bytesSent);
            if (bytesWritten <= 0) {
                return ESP_FAIL;
            }
            bytesSent = bytesSent + bytesWritten;
        }
        return ESP_OK;
    }

    static bool followRedirect(Job& job, Result& result, int redirectCount) {
        String nextUrl = webdoc::resolve(result.url.c_str(), result.location.c_str()).c_str();
        const bool dropsTls = result.url.startsWith("https://") && !nextUrl.startsWith("https://");
        if (!nextUrl.length() || dropsTls || redirectCount >= maxRedirects) {
            result.error = "Unsafe or excessive redirect";
            return false;
        }

        // Preserve the request body on 307 and 308.
        if (result.code == 303 || result.code == 301 || result.code == 302) {
            job.post = false;
            job.body = "";
        }
        result.url = nextUrl;
        result.encoding = "";
        result.type = "";
        result.location = "";
        return true;
    }

    static void readPageBody(esp_http_client_handle_t client, Result& result) {
        result.data = allocateResponseBuffer();
        if (!result.data) {
            result.error = "Not enough page memory";
            return;
        }

        const uint32_t deadline = millis() + 45000;
        while (result.size < maxResponseBytes && int32_t(millis() - deadline) < 0) {
            const size_t chunkSize = min(size_t(4096), maxResponseBytes - result.size);
            char* destination = reinterpret_cast<char*>(result.data + result.size);
            int bytesRead = esp_http_client_read(client, destination, chunkSize);
            if (bytesRead < 0) {
                result.error = "Connection interrupted";
                break;
            }
            if (bytesRead == 0) {
                break;
            }
            result.size = result.size + bytesRead;
            vTaskDelay(1);
        }
        result.data[result.size] = 0;
        if (esp_http_client_is_complete_data_received(client) || result.error.length()) {
            return;
        }
        if (result.size == maxResponseBytes) {
            result.error = "Page exceeds 256 KB";
        } else {
            result.error = "Incomplete response";
        }
    }

    static void readDirectResponse(esp_http_client_handle_t client, Result& result,
                                   int64_t contentLength) {
        if (result.code < 200 || result.code >= 300) {
            result.error = "HTTP " + String(result.code);
        } else if (contentLength > int64_t(maxResponseBytes)) {
            result.error = "Page exceeds 256 KB; try Assisted mode";
        } else if (result.encoding.length() && result.encoding != "identity") {
            result.error = "Compressed response unsupported in Direct mode";
        } else {
            readPageBody(client, result);
        }
    }

    static void loadDirectPage(Job& job, Result& result) {
        for (int redirectCount = 0; redirectCount <= maxRedirects;
             redirectCount = redirectCount + 1) {
            auto client = createDirectClient(result);
            if (!client) {
                result.error = "Not enough memory for HTTPS";
                return;
            }

            bool redirect = false;
            esp_err_t resultCode = sendDirectRequest(client, job);
            if (resultCode != ESP_OK) {
                result.error = connectionError(client, resultCode, false);
            } else {
                int64_t contentLength = esp_http_client_fetch_headers(client);
                result.code = esp_http_client_get_status_code(client);
                redirect = result.code >= 300 && result.code < 400 && result.location.length();
                if (!redirect) {
                    readDirectResponse(client, result, contentLength);
                }
            }

            esp_http_client_close(client);
            esp_http_client_cleanup(client);
            if (!redirect || !followRedirect(job, result, redirectCount)) {
                return;
            }
        }
    }

    static void worker(void* argument) {
        auto* browser = static_cast<WebApp*>(argument);
        BridgeSession session;
        while (true) {
            Job* job = nullptr;
            if (xQueueReceive(browser->requests, &job, pdMS_TO_TICKS(15000)) != pdTRUE) {
                session.close();
                browser->transportHeld = false;
                continue;
            }
            if (job->close) {
                session.close();
                browser->transportHeld = false;
                delete job;
                continue;
            }

            auto* result = new Result;
            result->remote = job->remote;
            result->url = job->url;
            result->generation = job->generation;
            result->scroll = job->scroll;
            result->pan = job->pan;

            const uint32_t startedMicros = micros();
            browser->transportHeld = true;
            if (job->remote) {
                session.perform(*job, *result);
            } else {
                session.close();
                loadDirectPage(*job, *result);
            }
            browser->transportHeld = session.client != nullptr;
            result->networkUs = micros() - startedMicros;

            // Ownership passes from the UI to this task and back through the queues.
            delete job;
            xQueueSend(browser->replies, &result, portMAX_DELAY);
        }
    }

    uint16_t pageBackground = 0xffff;
    uint16_t* frame = nullptr;
    bool card = false;
    int pendingScroll = 0;
    int historyIndex = -1;
    uint32_t lastFrame = 0;
    lgfx::LGFX_Sprite decoder;
    uint32_t networkUs = 0;
    uint32_t decodeUs = 0;
    uint32_t serverMs = 0;
    uint32_t captureMs = 0;
    uint32_t lastInteraction = 0;
    bool compactActions = false;
    bool passiveActive = false;
    bool awake = false;
    bool predict = false;
    wifi_ps_type_t savedPowerSave = WIFI_PS_MIN_MODEM;
    int unackedScroll = 0;
    int remoteY = 0;
    int remoteMax = 0;
    int viewTop = 0;
    int viewHeight = 236;
    int frameHeight = 0;
    int unackedPan = 0;
    int remoteX = 0;
    int remoteMaxX = 0;
    int viewLeft = 0;
    int viewWidth = 240;
    int bufferX = 0;
    int bufferY = 0;
    int bufferWidth = 240;
    int bufferHeight = 0;
    bool buffered = false;
    size_t frameCapacity = 0;
    uint32_t gestureId = 0;
    int gestureStartX = 0;
    int gestureStartY = 0;
    int gestureX = 0;
    int gestureY = 0;
    int gestureDelta = 0;
    int gesturePan = 0;
    bool gesturePending = false;
    bool gestureEnd = false;
    bool gestureActive = false;
    uint32_t frameHash = 0;
    uint32_t images = 0;
    bool unchanged = false;
    String bridge;
    String certificateAuthority;
    String token;
    bool systemRoots = false;
    String bridgeDraft;
    String keyDraft;
    String caDraft;
    bool systemDraft = true;
    String history[48];
    int historyCount = 0;
    bool historyMove = false;

    void submit(Job* job) {
        job->generation = generation;
        if (!requests) {
            delete job;
            return;
        }
        if (busy) {
            delete deferred;
            deferred = job;
            return;
        }
        if (WiFi.status() != WL_CONNECTED) {
            info = "Connect to WLAN first";
            delete job;
            return;
        }
        bool passive = job->passive;
        if (xQueueSend(requests, &job, 0) == pdTRUE) {
            busy = true;
            passiveActive = passive;
            info = "";
        } else {
            delete job;
        }
    }

    void remember() {
        if (historyMove) {
            historyMove = false;
            return;
        }
        if (historyIndex >= 0 && history[historyIndex] == url) {
            return;
        }
        historyCount = historyIndex + 1;
        if (historyCount == 48) {
            for (int index = 1; index < 48; index = index + 1) {
                history[index - 1] = history[index];
            }
            historyCount = 47;
        }
        history[historyCount] = url;
        historyCount = historyCount + 1;

        historyIndex = historyCount - 1;
        if (card) {
            SD_MMC.mkdir("/Interfaz/Web");
            File file = SD_MMC.open("/Interfaz/Web/history.json.tmp", FILE_WRITE);
            JsonDocument localDocument;
            for (int index = 0; index < historyCount; index = index + 1) {
                localDocument["urls"].add(history[index]);
            }
            if (file) {
                serializeJson(localDocument, file);
                file.close();
                SD_MMC.remove("/Interfaz/Web/history.json.bak");
                bool historyExists = SD_MMC.exists("/Interfaz/Web/history.json");
                if (historyExists) {
                    SD_MMC.rename("/Interfaz/Web/history.json", "/Interfaz/Web/history.json.bak");
                }
                if (!SD_MMC.rename("/Interfaz/Web/history.json.tmp",
                                   "/Interfaz/Web/history.json") &&
                    historyExists) {
                    SD_MMC.rename("/Interfaz/Web/history.json.bak", "/Interfaz/Web/history.json");
                }
            }
        }
    }

    void restoreHistory() {
        if (!card || historyCount) {
            return;
        }
        File file = SD_MMC.open("/Interfaz/Web/history.json");
        if (!file) {
            file = SD_MMC.open("/Interfaz/Web/history.json.bak");
        }
        JsonDocument localDocument;
        if (file && file.size() < 110000 && !deserializeJson(localDocument, file)) {
            for (JsonVariant jsonValue : localDocument["urls"].as<JsonArray>()) {
                String text = jsonValue.as<String>();
                if (historyCount < 48 && webdoc::valid(text.c_str())) {
                    history[historyCount] = text;
                    historyCount = historyCount + 1;
                }
            }
        }
        file.close();
        historyIndex = historyCount - 1;
    }

  public:
    webdoc::Document document;
    String url = "";
    String editText;
    String info;
    bool assisted = false;
    bool busy = false;
    bool exitRequested = false;
    bool fullscreen = false;
    int agent = 0;
    int resolution = 0;
    int zoom = 100;
    int focus = 0;
    int top = 0;
    int menu = 0;
    int choice = 0;
    int menuTop = 0;
    int edit = 0;
    int field = -1;
    unsigned frames = 0;
    int lastHttp = 0;
    const char* labels[13] = {"Enter address", "Back",       "Forward",     "Reload",
                              "Assisted mode", "History",    "New address", "Full screen",
                              "User agent",    "Resolution", "Zoom",        "Web Bridge settings",
                              "Exit"};
    const char* bridgeLabels[5] = {"Server address", "Access key", "Certificates", "Save",
                                   "Cancel"};
    const char* zoomLabels[8] = {"20%", "50%", "70%", "100%", "120%", "150%", "180%", "200%"};
    const int zoomValues[8] = {20, 50, 70, 100, 120, 150, 180, 200};
    const char* agents[2] = {"Mobile", "Desktop"};
    const char* sizes[3] = {"Fit screen (240 x 236)", "Mobile (360 x 640)", "Desktop (1280 x 720)"};
    const char* sizeIds[3] = {"fit", "mobile", "desktop"};

    int menuCount() const {
        if (menu == 2) {
            return 2;
        } else if (menu == 3) {
            return 3;
        } else if (menu == 4) {
            return 8;
        } else if (menu == 5) {
            return 5;
        } else {
            return webbridge::optionCount(assisted);
        }
    }

    const char* editorTitle() const {
        if (edit == 1) {
            return "Web address";
        } else if (edit == 3) {
            return "Bridge server address";
        } else if (edit == 4) {
            return "Bridge access key";
        } else {
            return "Web input";
        }
    }

    unsigned editorLimit() const {
        if (edit == 3) {
            return 512;
        } else if (edit == 4) {
            return 64;
        } else if (edit == 1) {
            return 2048;
        } else {
            return 4096;
        }
    }

    int viewportHeight() const {
        if (fullscreen) {
            return 320;
        } else {
            return 236;
        }
    }

    int viewportTop() const {
        if (fullscreen) {
            return 0;
        } else {
            return 60;
        }
    }

    int visibleRows() const {
        return viewportHeight() / 18;
    }

    void savePreferences() {
        if (!card) {
            return;
        }
        SD_MMC.mkdir("/Interfaz/Web");
        File file = SD_MMC.open("/Interfaz/Web/preferences.json.tmp", FILE_WRITE);
        JsonDocument localDocument;
        localDocument["agent"] = agent;
        localDocument["resolution"] = resolution;
        localDocument["fullscreen"] = fullscreen;
        localDocument["zoom"] = zoom;
        bool ok = file && serializeJson(localDocument, file) == measureJson(localDocument);
        file.close();
        if (ok) {
            SD_MMC.remove("/Interfaz/Web/preferences.json.bak");
            if (SD_MMC.exists("/Interfaz/Web/preferences.json")) {
                ok = SD_MMC.rename("/Interfaz/Web/preferences.json",
                                   "/Interfaz/Web/preferences.json.bak");
            }
            if (ok && !SD_MMC.rename("/Interfaz/Web/preferences.json.tmp",
                                     "/Interfaz/Web/preferences.json")) {
                SD_MMC.rename("/Interfaz/Web/preferences.json.bak",
                              "/Interfaz/Web/preferences.json");
            }
        }
    }

    void loadPreferences() {
        if (!card) {
            return;
        }
        File file = SD_MMC.open("/Interfaz/Web/preferences.json");
        if (!file) {
            file = SD_MMC.open("/Interfaz/Web/preferences.json.bak");
        }
        JsonDocument localDocument;
        if (file && file.size() < 1024 && !deserializeJson(localDocument, file)) {
            agent = constrain(localDocument["agent"].as<int>(), 0, 1);
            resolution = constrain(localDocument["resolution"].as<int>(), 0, 2);
            fullscreen = localDocument["fullscreen"] | false;
            int value = localDocument["zoom"] | 100;
            zoom = 100;
            for (int percent : zoomValues) {
                if (percent == value) {
                    zoom = percent;
                }
            }
        }
        file.close();
    }

    void begin(bool mounted) {
        card = mounted;
        exitRequested = false;
        if (!requests) {
            requests = xQueueCreate(1, sizeof(Job*));
            replies = xQueueCreate(1, sizeof(Result*));
            if (!requests || !replies ||
                xTaskCreatePinnedToCore(worker, "web-network", 8192, this, 1, &workerTask, 0) !=
                    pdPASS) {
                info = "Could not start web worker";
                return;
            }
        }
        loadBridge();
        loadPreferences();
        restoreHistory();
        if (document.rows.empty()) {
            document.add("Interfaz Web", {}, -1, -1, true);
            document.add("Direct: text and links over HTTPS.");
            document.add("Options > Enter address");
            document.add("Modern CSS/JavaScript: Assisted mode.");
        }
    }

    bool validBridge(JsonDocument& inputDocument) {
        return inputDocument["endpoint"].is<const char*>() &&
               inputDocument["token"].is<const char*>() &&
               webbridge::endpoint(inputDocument["endpoint"].as<const char*>()) &&
               webbridge::accessKey(inputDocument["token"].as<const char*>()) &&
               (inputDocument["trust"] == "system" ||
                inputDocument["ca"].as<String>().indexOf("BEGIN CERTIFICATE") >= 0);
    }

    void loadBridge() {
        token = "";
        certificateAuthority = token;
        bridge = certificateAuthority;
        systemRoots = false;
        if (!card) {
            return;
        }
        for (const char* path : {"/Interfaz/Web/bridge.json", "/Interfaz/Web/bridge.json.bak"}) {
            File file = SD_MMC.open(path);
            JsonDocument localDocument;
            bool ok = file && file.size() < 8192 && !deserializeJson(localDocument, file) &&
                      validBridge(localDocument);
            file.close();
            if (ok) {
                bridge = localDocument["endpoint"].as<String>();
                while (bridge.endsWith("/")) {
                    bridge.remove(bridge.length() - 1);
                }
                token = localDocument["token"].as<String>();
                systemRoots = localDocument["trust"] == "system";
                if (systemRoots) {
                    certificateAuthority = String("");
                } else {
                    certificateAuthority = localDocument["ca"].as<String>();
                }
                break;
            }
        }
    }

    bool saveBridge(JsonDocument& inputDocument) {
        if (!card || !validBridge(inputDocument) || measureJson(inputDocument) >= 8192) {
            return false;
        }
        SD_MMC.mkdir("/Interfaz");
        SD_MMC.mkdir("/Interfaz/Web");
        File file = SD_MMC.open("/Interfaz/Web/bridge.json.tmp", FILE_WRITE);
        bool ok = file && serializeJson(inputDocument, file) == measureJson(inputDocument);
        file.flush();
        file.close();
        File check = SD_MMC.open("/Interfaz/Web/bridge.json.tmp");
        JsonDocument localDocument;
        ok = ok && check && !deserializeJson(localDocument, check) && validBridge(localDocument) &&
             localDocument["endpoint"] == inputDocument["endpoint"] &&
             localDocument["token"] == inputDocument["token"] &&
             localDocument["ca"] == inputDocument["ca"] &&
             localDocument["trust"] == inputDocument["trust"];
        check.close();
        if (ok) {
            SD_MMC.remove("/Interfaz/Web/bridge.json.bak");
            bool existed = SD_MMC.exists("/Interfaz/Web/bridge.json");
            if (existed) {
                ok = SD_MMC.rename("/Interfaz/Web/bridge.json", "/Interfaz/Web/bridge.json.bak");
            }
            if (ok) {
                ok = SD_MMC.rename("/Interfaz/Web/bridge.json.tmp", "/Interfaz/Web/bridge.json");
            }
            if (!ok && existed) {
                SD_MMC.rename("/Interfaz/Web/bridge.json.bak", "/Interfaz/Web/bridge.json");
            }
        }
        if (ok) {
            generation = generation + 1;
            delete deferred;
            deferred = nullptr;
            unackedPan = 0;
            unackedScroll = 0;
            pendingScroll = 0;
            gestureActive = false;
            gesturePending = false;
            loadBridge();
        }
        return ok;
    }

    void configure() {
        String line = Serial.readStringUntil('\n');
        JsonDocument localDocument;
        bool ok = !deserializeJson(localDocument, line) && saveBridge(localDocument);
        Serial.printf("WEB_CONFIG ok=%d\n", ok);
    }

    void bridgeSettings() {
        generation = generation + 1;
        delete deferred;
        deferred = nullptr;
        unackedPan = 0;
        unackedScroll = 0;
        pendingScroll = 0;
        gestureActive = false;
        gesturePending = false;
        bridgeDraft = bridge;
        keyDraft = token;
        caDraft = certificateAuthority;
        systemDraft = systemRoots || !certificateAuthority.length();
        menu = 5;
        menuTop = 0;
        choice = 0;
    }

    void bridgeAction() {
        if (choice == 0) {
            if (bridgeDraft.length()) {
                editText = bridgeDraft;
            } else {
                editText = "https://";
            }
            edit = 3;
        } else if (choice == 1) {
            editText = keyDraft;
            edit = 4;
        } else if (choice == 2) {
            if (!systemDraft) {
                systemDraft = true;
                return;
            }
            if (!caDraft.length()) {
                File file = SD_MMC.open("/Interfaz/Web/ca.pem");
                if (file && file.size() < 6000) {
                    caDraft = file.readString();
                }
                file.close();
            }
            if (caDraft.indexOf("BEGIN CERTIFICATE") < 0) {
                info = "Copy a CA certificate to /Interfaz/Web/ca.pem first";
                return;
            }
            systemDraft = false;
        } else if (choice == 3) {
            bridgeDraft.trim();
            keyDraft.trim();
            while (bridgeDraft.endsWith("/")) {
                bridgeDraft.remove(bridgeDraft.length() - 1);
            }
            if (!webbridge::endpoint(bridgeDraft.c_str())) {
                info = "Enter an HTTPS server address without query or fragment";
                return;
            }
            if (!webbridge::accessKey(keyDraft.c_str())) {
                info = "Access key must contain 64 characters without spaces";
                return;
            }
            JsonDocument localDocument;
            localDocument["version"] = 1;
            localDocument["endpoint"] = bridgeDraft;
            localDocument["token"] = keyDraft;
            if (systemDraft) {
                localDocument["ca"] = String("");
            } else {
                localDocument["ca"] = caDraft;
            }
            if (systemDraft) {
                localDocument["trust"] = "system";
            } else {
                localDocument["trust"] = "custom";
            }
            if (saveBridge(localDocument)) {
                menuTop = 0;
                choice = 0;
                menu = 0;
                info = "Web Bridge settings saved";
            } else {
                info = "Could not save settings to memory card";
            }
        } else {
            menu = 1;
            menuTop = 0;
            choice = 0;
        }
    }

    void remote(const char* operation, int positionX = 0, int positionY = 0, int deltaY = 0,
                const String& text = "") {
        if (busy && !strcmp(operation, "frame")) {
            return;
        }
        if (!bridge.startsWith("https://") || !token.length() ||
            (!systemRoots && !certificateAuthority.length())) {
            info = "Open Options > Web Bridge settings to configure the server";
            return;
        }
        auto* job = new Job;
        job->url = bridge + "/v1/action";
        job->certificateAuthority = certificateAuthority;
        job->token = token;
        job->post = true;
        job->remote = true;
        job->passive = !strcmp(operation, "frame");
        job->compact =
            compactActions && (!strcmp(operation, "frame") || !strcmp(operation, "scroll") ||
                               !strcmp(operation, "tap") || !strcmp(operation, "drag"));
        JsonDocument localDocument;
        localDocument["op"] = operation;
        localDocument["screen_height"] = viewportHeight();
        localDocument["zoom"] = zoom;
        localDocument["scroll_buffer"] = true;
        localDocument["frame_hash"] = frameHash;
        if (strcmp(operation, "frame")) {
            lastInteraction = millis();
        } else {
            localDocument["frame_hash"] = frameHash;
        }
        if (agent) {
            localDocument["agent"] = "desktop";
        } else {
            localDocument["agent"] = "mobile";
        }
        localDocument["resolution"] = sizeIds[resolution];
        if (!strcmp(operation, "navigate")) {
            localDocument["url"] = url;
        }
        if (!strcmp(operation, "tap")) {
            localDocument["x"] = positionX;
            localDocument["y"] = positionY;
        }
        if (!strcmp(operation, "scroll")) {
            localDocument["dy"] = deltaY;
            job->scroll = deltaY;
        }
        if (!strcmp(operation, "text")) {
            localDocument["text"] = text;
        }
        if (!strcmp(operation, "drag")) {
            localDocument["id"] = gestureId;
            localDocument["x0"] = gestureStartX;
            localDocument["y0"] = gestureStartY;
            localDocument["x"] = gestureX;
            localDocument["y"] = gestureY;
            localDocument["end"] = gestureEnd;
            job->scroll = gestureDelta;
            job->pan = gesturePan;
            gesturePan = 0;
            gestureDelta = 0;
            gesturePending = false;
        }
        serializeJson(localDocument, job->body);
        submit(job);
    }

    void navigate(String address, bool rememberMove = false, const String& post = "",
                  bool isPost = false) {
        address.trim();
        if (address.indexOf("://") < 0) {
            address = "https://" + address;
        }
        if (!webdoc::valid(address.c_str())) {
            info = "Enter an HTTP or HTTPS address";
            return;
        }
        generation = generation + 1;
        info = "";
        url = address;
        top = 0;
        focus = 0;
        historyMove = rememberMove;
        unackedPan = 0;
        unackedScroll = 0;
        pendingScroll = 0;
        predict = false;
        frameHash = 0;
        gestureActive = false;
        gesturePending = false;
        gesturePan = 0;
        gestureDelta = 0;
        if (assisted) {
            remote("navigate");
        } else {
            auto* job = new Job;
            job->url = url;
            job->body = post;
            job->post = isPost;
            submit(job);
        }
    }

    bool acceptFrame(Result* result) {
        if (result->size < 4) {
            info = "Invalid bridge response";
            return true;
        }
        uint32_t frameBytes = uint32_t(result->data[0]) | (uint32_t(result->data[1]) << 8) |
                              (uint32_t(result->data[2]) << 16) | (uint32_t(result->data[3]) << 24);
        JsonDocument meta;
        if (frameBytes > 16384 || 4 + frameBytes > result->size ||
            deserializeJson(meta, result->data + 4, frameBytes) || meta["width"] != 240 ||
            meta["height"] != viewportHeight()) {
            info = "Invalid bridge frame";
            return true;
        }
        pageBackground = meta["background"] | uint16_t(0xffff);
        compactActions = meta["compact_actions"] == true;
        unchanged = meta["unchanged"] == true;
        if (unchanged && (!frame || meta["frame_hash"].as<uint32_t>() != frameHash)) {
            info = "Bridge frame mismatch";
            return true;
        }
        int localBufferWidth = meta["buffer"]["width"] | 240;
        int localBufferHeight = meta["buffer"]["height"] | viewportHeight();
        if (localBufferWidth < 1 || localBufferWidth > 416 || localBufferHeight < 1 ||
            localBufferHeight > 672) {
            info = "Invalid scroll buffer";
            return true;
        }
        uint32_t start = micros();
        if (!unchanged) {
            if (decoder.width() != localBufferWidth || decoder.height() != localBufferHeight) {
                decoder.deleteSprite();
                decoder.setPsram(true);
                decoder.setColorDepth(16);
                decoder.createSprite(localBufferWidth, localBufferHeight);
            }
            size_t needed = size_t(localBufferWidth) * localBufferHeight * 2;
            if (frameCapacity < needed) {
                heap_caps_free(frame);
                frame = (uint16_t*)heap_caps_malloc(needed, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
                if (frame) {
                    frameCapacity = needed;
                } else {
                    frameCapacity = 0;
                }
            }
            if (!frame || !decoder.getBuffer()) {
                info = "Not enough frame memory";
                return true;
            }
            if (4 + frameBytes == result->size ||
                !decoder.drawJpg(result->data + 4 + frameBytes, result->size - 4 - frameBytes)) {
                info = "Could not decode browser frame";
                return true;
            }
            const auto* source = static_cast<const uint16_t*>(decoder.getBuffer());
            for (int index = 0; index < localBufferWidth * localBufferHeight; index = index + 1) {
                frame[index] = __builtin_bswap16(source[index]);
            }
            images = images + 1;
            frameHeight = viewportHeight();
        }
        decodeUs = micros() - start;
        serverMs = meta["server_ms"] | 0;
        captureMs = meta["capture_ms"] | 0;
        frameHash = meta["frame_hash"] | 0u;
        unackedScroll = unackedScroll - result->scroll;
        unackedPan = unackedPan - result->pan;
        buffered = meta["buffer"].is<JsonObject>();
        bufferWidth = localBufferWidth;
        bufferHeight = localBufferHeight;
        bufferX = meta["buffer"]["x"] | 0;
        bufferY = meta["buffer"]["y"] | 0;
        remoteX = meta["scroll"]["x"] | 0;
        remoteMaxX = meta["scroll"]["maximum_x"] | 0;
        viewLeft = meta["scroll"]["left"] | 0;
        viewWidth = meta["scroll"]["width"] | 240;
        predict = meta["scroll"]["predict"] | false;
        remoteY = meta["scroll"]["y"] | 0;
        remoteMax = meta["scroll"]["maximum"] | 0;
        viewTop = constrain(meta["scroll"]["top"] | 0, 0, viewportHeight() - 1);
        viewHeight =
            constrain(meta["scroll"]["height"] | viewportHeight(), 1, viewportHeight() - viewTop);
        frames = frames + 1;
        url = meta["url"].as<String>();
        if (url.startsWith("http")) {
            remember();
        }
        if (meta["input"] == true) {
            editText = meta["value"].as<String>();
            field = -1;
            edit = 2;
        }
        return !unchanged || result->scroll || edit;
    }

    bool networkReleased() const {
        return !transportHeld && !busy;
    }

    bool poll(Renderer& renderer, bool visible, bool keepSession) {
        bool wantAwake = visible && assisted;
        if (wantAwake && !awake && WiFi.status() == WL_CONNECTED) {
            esp_wifi_get_ps(&savedPowerSave);
            esp_wifi_set_ps(WIFI_PS_NONE);
            awake = true;
        } else if (!wantAwake && awake) {
            esp_wifi_set_ps(savedPowerSave);
            awake = false;
        }
        Result* result = nullptr;
        bool changed = false;
        if (replies && xQueueReceive(replies, &result, 0) == pdTRUE) {
            busy = false;
            if (result->generation == generation) {
                networkUs = result->networkUs;
                lastHttp = result->code;
                if (result->error.length()) {
                    info = result->error;
                    unackedPan = 0;
                    unackedScroll = 0;
                    pendingScroll = 0;
                    changed = true;
                } else if (result->remote) {
                    changed = acceptFrame(result);
                } else if (result->type.indexOf("text/html") >= 0 ||
                           result->type.indexOf("text/plain") >= 0 || !result->type.length()) {
                    url = result->url;
                    if (result->type.indexOf("text/plain") >= 0) {
                        document.rows.clear();
                        document.fields.clear();
                        document.forms.clear();
                        document.truncated = false;
                        document.wrapped(webdoc::Text((char*)result->data, result->size));
                        document.finishLimit();
                    } else {
                        document.parse((char*)result->data, result->size, url.c_str());
                    }
                    top = 0;
                    focus = 0;
                    frames = frames + 1;
                    remember();
                    changed = true;
                } else {
                    info = "This content type requires Assisted mode";
                    changed = true;
                }
            }
            delete result;
            lastFrame = millis();
        }
        if (keepSession) {
            releaseSent = false;
        } else if (!releaseSent && requests && !busy) {
            auto* stop = new Job;
            stop->close = true;
            if (xQueueSend(requests, &stop, 0) == pdTRUE) {
                releaseSent = true;
                generation = generation + 1;
                delete deferred;
                deferred = nullptr;
                unackedPan = 0;
                unackedScroll = 0;
                pendingScroll = 0;
                gestureActive = false;
                gesturePending = false;
                gestureDelta = 0;
            } else {
                delete stop;
            }
        }
        if (edit && deferred) {
            delete deferred;
            deferred = nullptr;
            unackedPan = 0;
            unackedScroll = 0;
            pendingScroll = 0;
        }
        if (visible && !busy && gesturePending && !info.length()) {
            remote("drag");
        }
        if (visible && !busy && !menu && !edit && !info.length()) {
            if (assisted && pendingScroll) {
                int deltaY = pendingScroll;
                pendingScroll = 0;
                remote("scroll", 0, 0, deltaY);
            } else if (deferred) {
                auto* job = deferred;
                deferred = nullptr;
                submit(job);
            } else if (assisted && frame) {
                const uint32_t elapsedSinceFrame = millis() - lastFrame;
                uint32_t frameInterval;
                if (unchanged && millis() - lastInteraction > 1500) {
                    frameInterval = 80u;
                } else {
                    frameInterval = 0u;
                }
                if (elapsedSinceFrame >= frameInterval) {
                    remote("frame");
                }
            }
        }
        return changed;
    }

    void beginTouch(int positionX, int positionY) {
        gestureId = gestureId + 1;
        gestureX = positionX;
        gestureStartX = gestureX;
        gestureY = positionY;
        gestureStartY = gestureY;
        gesturePan = 0;
        gestureDelta = 0;
        gestureEnd = false;
        gestureActive = true;
        gesturePending = true;
        lastInteraction = millis();
    }

    void moveTouch(int positionX, int positionY, bool end) {
        if (!gestureActive) {
            return;
        }
        int nextY = constrain(positionY, 0, viewportHeight() - 1);
        int nextX = constrain(positionX, 0, 239);
        gesturePan = gesturePan + (gestureX - nextX);
        unackedPan = unackedPan + (gestureX - nextX);
        gestureDelta = gestureDelta + (gestureY - nextY);
        unackedScroll = unackedScroll + (gestureY - nextY);
        gestureX = nextX;
        gestureY = nextY;
        gestureEnd = end;
        gesturePending = true;
        if (end) {
            gestureActive = false;
        }
        lastInteraction = millis();
    }

    void startAddress() {
        editText = url;
        edit = 1;
        menu = 0;
    }

    void finish(bool accept) {
        int kind = edit;
        edit = 0;
        if (!accept) {
            return;
        }
        if (kind == 3) {
            bridgeDraft = editText;
            return;
        }
        if (kind == 4) {
            keyDraft = editText;
            return;
        }
        if (kind == 1) {
            navigate(editText);
        } else if (assisted) {
            remote("text", 0, 0, 0, editText);
        } else if (field >= 0 && field < int(document.fields.size())) {
            document.fields[field].value = editText.c_str();
        }
    }

    void activate(int row) {
        if (row < 0 || row >= int(document.rows.size())) {
            return;
        }
        auto& selectedRow = document.rows[row];
        focus = row;
        if (selectedRow.field >= 0) {
            field = selectedRow.field;
            editText = document.fields[field].value.c_str();
            edit = 2;
        } else if (selectedRow.form >= 0) {
            auto& form = document.forms[selectedRow.form];
            auto data = document.formData(selectedRow.form);
            String target = form.action.c_str();
            if (form.method == "post") {
                navigate(target, false, data.c_str(), true);
            } else {
                if (target.indexOf('#') < 0) {
                    target = target.substring(0, target.length());
                } else {
                    target = target.substring(0, target.indexOf('#'));
                }
                if (target.indexOf('?') < 0) {
                    target.concat("?");
                } else {
                    target.concat("&");
                }
                navigate(target + data.c_str());
            }
        } else if (!selectedRow.link.empty()) {
            navigate(selectedRow.link.c_str());
        }
    }

    void scroll(int deltaY) {
        if (assisted) {
            lastInteraction = millis();
            int next = constrain(pendingScroll + deltaY, -1200, 1200);
            unackedScroll = unackedScroll + (next - pendingScroll);
            pendingScroll = next;
        } else {
            int navigationStep;
            if (deltaY > 0) {
                navigationStep = 3;
            } else {
                navigationStep = -3;
            }
            focus = constrain(focus + navigationStep, 0, max(0, int(document.rows.size()) - 1));
        }
    }

    void action() {
        if (menu == 5) {
            bridgeAction();
            return;
        }
        int pick;
        if (menu == 1) {
            pick = webbridge::optionId(choice, assisted);
        } else {
            pick = choice;
        }
        if (menu == 2 || menu == 3 || menu == 4) {
            if (menu == 2) {
                agent = pick;
            } else if (menu == 3) {
                resolution = pick;
            } else {
                zoom = zoomValues[constrain(pick, 0, 7)];
            }
            menuTop = 0;
            choice = 0;
            menu = 0;
            generation = generation + 1;
            unackedPan = 0;
            unackedScroll = 0;
            pendingScroll = 0;
            predict = false;
            frameHash = 0;
            gestureActive = false;
            gesturePending = false;
            gestureDelta = 0;
            savePreferences();
            remote("configure");
            return;
        }
        menu = 0;
        if (pick == 0) {
            startAddress();
        } else if (pick == 1) {
            if (assisted) {
                remote("back");
            } else if (historyIndex > 0) {

                historyIndex = historyIndex - 1;
                navigate(history[historyIndex], true);
            }
        } else if (pick == 2) {
            if (assisted) {
                remote("forward");
            } else if (historyIndex + 1 < historyCount) {

                historyIndex = historyIndex + 1;
                navigate(history[historyIndex], true);
            }
        } else if (pick == 3) {
            if (assisted) {
                remote("reload");
            } else if (url.length()) {
                navigate(url, true);
            } else {
                startAddress();
            }
        } else if (pick == 4) {
            assisted = !assisted;
            if (url.length()) {
                navigate(url);
            } else {
                startAddress();
            }
        } else if (pick == 5) {
            if (assisted) {
                info = "History is available in Direct mode";
                return;
            }
            document.rows.clear();
            for (int index = historyCount - 1; index >= 0; index = index - 1) {
                document.wrapped(history[index].c_str(), history[index].c_str());
            }
            top = 0;
            focus = 0;
        } else if (pick == 6) {
            startAddress();
            editText = "";
        } else if (pick == 12) {
            exitRequested = true;
        } else if (pick == 11) {
            bridgeSettings();
        } else if (pick == 7) {
            fullscreen = !fullscreen;
            generation = generation + 1;
            unackedPan = 0;
            unackedScroll = 0;
            pendingScroll = 0;
            gestureActive = false;
            gesturePending = false;
            gestureDelta = 0;
            predict = false;
            frameHash = 0;
            savePreferences();
            if (assisted) {
                remote("configure");
            }
        } else if (pick == 8) {
            menu = 2;
            choice = agent;
            menuTop = 0;
        } else if (pick == 9) {
            menu = 3;
            choice = resolution;
            menuTop = 0;
        } else if (pick == 10) {
            menu = 4;
            choice = 0;
            for (int index = 0; index < 8; index = index + 1) {
                if (zoomValues[index] == zoom) {
                    choice = index;
                }
            }
            menuTop = 0;
        }
    }

    void key(int key) {
        if (info.length()) {
            if (key == 0 || key == 1 || key == 6) {
                info = "";
            }
            return;
        }
        if (menu) {
            if (key == 2 || key == 3) {
                int navigationStep;
                if (key == 2) {
                    navigationStep = menuCount() - 1;
                } else {
                    navigationStep = 1;
                }
                choice = (choice + navigationStep) % menuCount();
            } else if (key == 0 || key == 6) {
                action();
            } else if (key == 1) {
                if (menu > 1) {
                    menu = 1;
                    menuTop = 0;
                    choice = 0;
                } else {
                    menu = 0;
                }
            }
            return;
        }
        if (key == 0) {
            if (gestureActive) {
                moveTouch(gestureX, gestureY, true);
            }
            menu = 1;
            menuTop = 0;
            choice = 0;
        } else if (key == 1) {
            if (assisted) {
                remote("back");
            } else if (historyIndex > 0) {

                historyIndex = historyIndex - 1;
                navigate(history[historyIndex], true);
            } else {
                exitRequested = true;
            }
        } else if (key == 6) {
            if (assisted) {
                remote("tap", 120, viewportHeight() / 2);
            } else {
                activate(focus);
            }
        } else if (key == 2 || key == 3) {
            if (assisted) {
                if (key == 2) {
                    scroll(-100);
                } else {
                    scroll(100);
                }
            } else {
                int navigationStep;
                if (key == 2) {
                    navigationStep = -1;
                } else {
                    navigationStep = 1;
                }
                focus = constrain(focus + navigationStep, 0, max(0, int(document.rows.size()) - 1));
            }
        } else if (key == 4 || key == 5) {
            if (assisted) {
                if (key == 4) {
                    scroll(-200);
                } else {
                    scroll(200);
                }
            } else {
                int navigationStep;
                if (key == 4) {
                    navigationStep = -12;
                } else {
                    navigationStep = 12;
                }
                focus = constrain(focus + navigationStep, 0, max(0, int(document.rows.size()) - 1));
            }
        }
    }

    void draw(Renderer& renderer) {
        if (!fullscreen) {
            renderer.chrome("Web", art::web, "Options", "Back");
            renderer.restore(76, 32, 164, 28);
            if (assisted) {
                renderer.text(agents[agent], 78, 35, 13, 0xffff, 92);
            } else {
                renderer.text("Direct / Text", 78, 35, 13, 0xffff, 92);
            }
            const char* protocolLabel;
            if (busy && !assisted) {
                protocolLabel = "Loading...";
            } else if (!url.length()) {
                protocolLabel = "";
            } else if (url.startsWith("https://")) {
                protocolLabel = "HTTPS";
            } else {
                protocolLabel = "HTTP";
            }
            renderer.text(protocolLabel, 174, 35, 13, 0xffff, 62);
        }
        if (assisted) {
            renderer.rect(0, viewportTop(), 240, viewportHeight(), pageBackground);
        } else {
            renderer.rect(0, viewportTop(), 240, viewportHeight(), 0xffff);
        }
        renderer.themedText = false;
        if (assisted) {
            if (frame && frameHeight == viewportHeight()) {
                int deltaY;
                if (predict) {
                    deltaY = constrain(remoteY + unackedScroll, 0, remoteMax) - remoteY;
                } else {
                    deltaY = 0;
                }
                if (buffered) {
                    int deltaX;
                    if (predict) {
                        deltaX = constrain(remoteX + unackedPan, 0, remoteMaxX) - remoteX;
                    } else {
                        deltaX = 0;
                    }
                    int start = max(viewLeft, viewLeft - bufferX - deltaX);
                    int end = min(viewLeft + viewWidth, viewLeft + bufferWidth - bufferX - deltaX);
                    start = max(0, start);
                    end = min(240, end);
                    for (int positionY = max(0, viewTop);
                         positionY < min(viewportHeight(), viewTop + viewHeight);
                         positionY = positionY + 1) {
                        int sourceY = bufferY + positionY - viewTop + deltaY;
                        if (sourceY >= 0 && sourceY < bufferHeight && end > start) {
                            memcpy(renderer.pixels + (viewportTop() + positionY) * 240 + start,
                                   frame + sourceY * bufferWidth + bufferX + start - viewLeft +
                                       deltaX,
                                   (end - start) * 2);
                        }
                    }
                } else {
                    int shift = constrain(-deltaY, -viewHeight + 1, viewHeight - 1);
                    for (int positionY = 0; positionY < viewportHeight();
                         positionY = positionY + 1) {
                        int source = webscroll::sourceRow(positionY, viewTop, viewHeight, shift);
                        if (source >= 0) {
                            memcpy(renderer.pixels + (viewportTop() + positionY) * 240,
                                   frame + source * 240, 480);
                        }
                    }
                }
            } else {
                renderer.text("Server-assisted browsing", 8, 80, 16, 0);
                renderer.text("Options > Enter address", 8, 110, 13, 0);
            }
        } else {
            auto layout = renderer.rows(top, focus, document.rows.size(), visibleRows(), 0,
                                        viewportTop(), 232, 18);
            for (int index = layout.first; index < layout.end; index = index + 1) {
                auto& row = document.rows[index];
                int positionY = layout.rowPositionY(index);
                bool interactive = !row.link.empty() || row.field >= 0 || row.form >= 0;
                if (index == focus && interactive) {
                    renderer.rect(0, positionY, 232, 18, Renderer::rgb(198, 229, 248));
                }
                String text = row.text.c_str();
                if (row.field >= 0) {
                    auto& formField = document.fields[row.field];
                    if (!formField.value.empty()) {
                        const char* displayValue;
                        if (formField.type == "password") {
                            displayValue = "********";
                        } else {
                            displayValue = formField.value.c_str();
                        }
                        text = String("[") + displayValue + "]";
                    }
                }
                if (interactive) {
                    renderer.text(text, 4, positionY, 13, Renderer::rgb(0, 70, 145), 224);
                } else {
                    renderer.text(text, 4, positionY, 13, 0, 224);
                }
            }
            renderer.endRows();
            renderer.scrollbar(234, viewportTop(), viewportHeight() - 2, document.rows.size(),
                               visibleRows(), top);
        }
        if (fullscreen && !menu && !info.length()) {
            renderer.rect(216, 296, 24, 24, Renderer::rgb(35, 40, 45));
            renderer.text("...", 219, 296, 17, 0xffff, 20);
        }
        renderer.themedText = true;
        if (menu) {
            if (fullscreen) {
                labels[7] = "Exit full screen";
            } else {
                labels[7] = "Full screen";
            }
            if (assisted) {
                labels[4] = "Direct mode";
            } else {
                labels[4] = "Assisted mode";
            }
            const char* visible[13];
            for (int index = 0; index < webbridge::optionCount(assisted); index = index + 1) {
                visible[index] = labels[webbridge::optionId(index, assisted)];
            }
            if (keyDraft.length() == 64) {
                bridgeLabels[1] = "Access key: configured";
            } else {
                bridgeLabels[1] = "Access key: not set";
            }
            if (systemDraft) {
                bridgeLabels[2] = "Certificates: Public roots";
            } else {
                bridgeLabels[2] = "Certificates: Saved CA";
            }
            renderer.dimForDialog();
            const char* const* menuLabels;
            if (menu == 2) {
                menuLabels = agents;
            } else if (menu == 3) {
                menuLabels = sizes;
            } else if (menu == 4) {
                menuLabels = zoomLabels;
            } else if (menu == 5) {
                menuLabels = bridgeLabels;
            } else {
                menuLabels = visible;
            }
            renderer.nativeMenu(menuLabels, menuCount(), choice, menuTop);
            renderer.restore(0, 297, 240, 23);
            renderer.softkeyText("Select", 0);
            renderer.softkeyText("Cancel", 185);
        }
        if (info.length()) {
            renderer.note(info);
        }
    }

    void diagnostics() {
        Serial.printf(
            "WEB assisted=%d busy=%d edit=%d rows=%u frames=%u http=%d error=%d bridge=%d "
            "settings=%d menu=%d choice=%d roots=%d agent=%d resolution=%d fullscreen=%d "
            "images=%lu net_us=%lu decode_us=%lu server_ms=%lu capture_ms=%lu zoom=%d buffer_w=%d "
            "buffer_h=%d pan=%d scroll=%d pending=%d heap=%u largest=%u psram=%u\n",
            assisted, (busy && !passiveActive) || deferred || pendingScroll || gesturePending, edit,
            unsigned(document.rows.size()), frames, lastHttp, info.length() > 0,
            bridge.length() > 0, menu == 5, menu, choice, systemRoots, agent, resolution,
            fullscreen, (unsigned long)images, (unsigned long)networkUs, (unsigned long)decodeUs,
            (unsigned long)serverMs, (unsigned long)captureMs, zoom, bufferWidth, bufferHeight,
            remoteX, remoteY, unackedScroll, (unsigned)ESP.getFreeHeap(),
            unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
            unsigned(ESP.getFreePsram()));
    }
};
