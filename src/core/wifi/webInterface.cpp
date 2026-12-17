#include "webInterface.h"
#include "core/display.h"    // using displayRedStripe as error msg
#include "core/mykeyboard.h" // using keyboard when calling rename
#include "core/passwords.h"
#include "core/ram_profile.h"
#include "core/sd_functions.h" // using sd functions called to rename and manage sd files
#include "core/serialcmds.h"
#include "core/settings.h"
#include "core/utils.h"
#include "core/wifi/wifi_common.h" // using common wifisetup
#include "esp_task_wdt.h"
#if defined(HAS_TOUCH)
#include "hal/inputs/touch.h"
#endif
#include "modules/eye_of_ra/eye_of_ra.h"
#include "webFiles.h"
#include <MD5Builder.h>
#include <cstddef>
#include <esp32-hal-psram.h>
#include <esp_heap_caps.h>
#include <globals.h>

File uploadFile;
FS _webFS = LittleFS;
// WiFi as a Client
const int default_webserverporthttp = 80;

// WiFi as an Access Point (standard RFC 1918 private LAN IP)
IPAddress AP_GATEWAY(192, 168, 4, 1); // Gateway

AsyncWebServer *server = nullptr; // initialise webserver
const char *host = "eyeofra";
String uploadFolder = "";
static bool mdnsRunning = false;
static bool s_corsHeaderAdded = false;
static bool s_screenLoggingActive = false;
static volatile bool s_screenReqBusy = false;
static uint8_t *gScreenBinBuffer = nullptr;
static size_t gScreenBinBufferSize = 0;

// Generate random token
String generateToken(int length = 24) {
    String token = "";
    const char charset[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    for (int i = 0; i < length; i++) { token += charset[random(0, sizeof(charset) - 1)]; }
    return token;
}

/**********************************************************************
**  Function: stopWebUi
**  Turn off the WebUI
**********************************************************************/
void stopWebUi() {
    if (s_screenLoggingActive) {
        tft.setLogging(false);
        s_screenLoggingActive = false;
    }
    s_screenReqBusy = false;
    isWebUIActive = false;
    if (server) {
        server->end();
        server->~AsyncWebServer();
        free(server);
        server = nullptr;
    }
    if (gScreenBinBuffer) {
        free(gScreenBinBuffer);
        gScreenBinBuffer = nullptr;
        gScreenBinBufferSize = 0;
    }
    if (mdnsRunning) {
        MDNS.end();
        mdnsRunning = false;
    }
}

/**********************************************************************
**  Function: cleanlyStopWebUiForWiFiFeature
**  Cleanly stop WebUI and AP mode before starting a WiFi feature
**  This prevents WiFi mode conflicts when features need exclusive control
**********************************************************************/
void cleanlyStopWebUiForWiFiFeature() {
    // Only proceed if WebUI is active
    if (!isWebUIActive && !server) { return; }

    // Brief notification (non-blocking)
    Serial.println("Stopping WebUI for WiFi feature...");

    // Stop the WebUI
    if (server) {
        stopWebUi();
        // Give the web server time to fully shut down
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    // Disconnect WiFi AP mode if it's the WebUI's AP
    // Check if we're in AP or APSTA mode (used by WebUI)
    wifi_mode_t currentMode = WiFi.getMode();
    if (currentMode == WIFI_MODE_AP || currentMode == WIFI_MODE_APSTA) {
        wifiDisconnect();
        // Give WiFi time to fully disconnect
        vTaskDelay(pdMS_TO_TICKS(250));
    }

    Serial.println("WebUI stopped, starting WiFi feature...");
}
/**********************************************************************
**  Function: loopOptionsWebUi
**  Display options to launch the WebUI
**********************************************************************/
void loopOptionsWebUi() {
    if (isWebUIActive) {
        bool opt = (WiFi.getMode() == WIFI_MODE_AP || WiFi.getMode() == WIFI_MODE_APSTA);
        std::vector<Option> webOpts = {
            {"Stop WebUI",   stopWebUi                   },
            {"WebUI Screen", lambdaHelper(startWebUi, opt)},
            {"Back",         []() {}                     },
        };
        loopOptions(webOpts, MENU_TYPE_SUBMENU, "WebUI");
        return;
    }
    std::vector<Option> webOpts = {
        {"AP Mode (192.168.4.1)", lambdaHelper(startWebUi, true) },
        {"My Network (STA)",      lambdaHelper(startWebUi, false)},
        {"Back",                  []() {}                        },
    };
    loopOptions(webOpts, MENU_TYPE_SUBMENU, "WebUI");
}

/**********************************************************************
**  Function: humanReadableSize
** Make size of files human readable
** source: https://github.com/CelliesProjects/minimalUploadAuthESP32
**********************************************************************/
String humanReadableSize(uint64_t bytes) {
    if (bytes < 1024) return String(bytes) + " B";
    else if (bytes < (1024 * 1024)) return String(bytes / 1024.0) + " kB";
    else if (bytes < (1024 * 1024 * 1024)) return String(bytes / 1024.0 / 1024.0) + " MB";
    else return String(bytes / 1024.0 / 1024.0 / 1024.0) + " GB";
}

/**********************************************************************
**  Function: listFiles
**  list all of the files, if ishtml=true, return html rather than simple text
**********************************************************************/
String listFiles(FS &fs, const String &folder) {
    // log_i("Listfiles Start");
    String returnText = "pa:" + folder + ":0\n";
    // Serial.println("Listing files stored on SD");

    _webFS = fs;

    File root = fs.open(folder);
    uploadFolder = folder;
    if (!root || !root.isDirectory()) {
        if (root) { root.close(); }
        return returnText;
    }

    while (true) {
        bool isDir;
        String fullPath = root.getNextFileName(&isDir);
        String nameOnly = fullPath.substring(fullPath.lastIndexOf("/") + 1);
        if (fullPath == "") { break; }
        // Serial.printf("Path: %s (isDir: %d)\n", fullPath.c_str(), isDir);

        if (esp_get_free_heap_size() > (String("Fo:" + nameOnly + ":0\n").length()) + 1024) {
            if (isDir) {
                // Serial.printf("Directory: %s\n", fullPath.c_str());
                returnText += "Fo:" + nameOnly + ":0\n";
            } else {
                // For files, we need to get the size, so we open the file briefly
                // Serial.printf("Opening file for size check: %s\n", fullPath.c_str());
                File file = fs.open(fullPath);
                // Serial.printf("File size: %llu bytes\n", file.size());
                if (file) {
                    returnText += "Fi:" + nameOnly + ":" + humanReadableSize(file.size()) + "\n";
                    file.close();
                }
            }
        } else break;
        delay(1);
    }
    root.close();
    // log_i("ListFiles End");
    return returnText;
}

/**********************************************************************
**  Function: checkUserWebAuth
** used by server->on functions to discern whether a user has the correct
** httpapitoken OR is authenticated by username and password
**********************************************************************/
bool checkUserWebAuth(AsyncWebServerRequest *request, bool onFailureReturnLoginPage = false) {
    if (request->hasHeader("Cookie")) {
        const AsyncWebHeader *cookie = request->getHeader("Cookie");
        String c = cookie->value();
        int idx = c.indexOf("EOR_SESSION=");
        if (idx != -1) {
            int start = idx + 12;
            int end = c.indexOf(';', start);
            if (end == -1) end = c.length();
            String token = c.substring(start, end);
            if (bruceConfig.isValidWebUISession(token)) { return true; }
        }
    }
    if (onFailureReturnLoginPage) {
        serveWebUIFile(request, "login.html", "text/html", true, login_html, login_html_size);
    } else {
        request->send(401, "text/plain", "Unauthorized");
    }
    return false;
}

/**********************************************************************
**  Function: createDirRecursive
** Create folders recursivelly
**********************************************************************/
void createDirRecursive(const String &path, FS fs) {
    String currentPath = "";
    int startIndex = 0;
    // Serial.print("Verifying folder: ");
    // Serial.println(path);

    while (startIndex < path.length()) {
        int endIndex = path.indexOf("/", startIndex);
        if (endIndex == -1) endIndex = path.length();

        currentPath += path.substring(startIndex, endIndex);
        if (currentPath.length() > 0) {
            if (!fs.exists(currentPath)) {
                fs.mkdir(currentPath);
                // Serial.print("Creating folder: ");
                // Serial.println(currentPath);
            }
        }

        if (endIndex < path.length()) { currentPath += "/"; }
        startIndex = endIndex + 1;
    }
}
/**********************************************************************
**  Function: handleUpload
** handles uploads to the filserver
**********************************************************************/
void handleUpload(
    AsyncWebServerRequest *request, String filename, size_t index, uint8_t *data, size_t len, bool final
) {
    if (checkUserWebAuth(request)) {
        if (uploadFolder == "/") uploadFolder = "";
        if (!index) {
            if (request->hasArg("password")) filename = filename + ".enc";
            String relativePath = filename;
            String fullPath = uploadFolder + "/" + relativePath;
            String dirPath = fullPath.substring(0, fullPath.lastIndexOf("/"));
            if (dirPath.length() > 0) { createDirRecursive(dirPath, _webFS); }
            // Bounded open retry (never infinite-loop inside AsyncTCP task)
            for (int attempt = 0; attempt < 2; ++attempt) {
                request->_tempFile = _webFS.open(uploadFolder + "/" + filename, "w");
                if (request->_tempFile) { break; }
                vTaskDelay(pdMS_TO_TICKS(5));
            }
            if (!request->_tempFile) {
                Serial.println("Failed to open upload file: " + uploadFolder + "/" + filename);
                return;
            }
        }

        if (len) {
            if (request->hasArg("password")) {
                if (index != 0) {
                    request->send(413, "text/plain", "Encrypted upload too large");
                    return;
                }
                String enc_password = request->arg("password");
                String plaintext = String((char *)data).substring(0, len);
                String cyphertxt = encryptString(plaintext, enc_password);
                if (cyphertxt == "") { return; }
                if (request->_tempFile)
                    request->_tempFile.write((const uint8_t *)cyphertxt.c_str(), cyphertxt.length());
            } else {
                if (request->_tempFile) request->_tempFile.write(data, len);
            }
        }
        if (final) {
            // close the file handle as the upload is now done
            if (request->_tempFile) request->_tempFile.close();
        }
    }
}

void notFound(AsyncWebServerRequest *request) { request->send(404, "text/plain", "Nothing in here Sharky"); }

/**********************************************************************
**  Function: drawWebUiScreen
**  Draw information on screen of WebUI.
**********************************************************************/
void drawWebUiScreen(bool mode_ap) {
    drawMainBorderWithTitle("WebUI", true);

    String txt;
    if (!mode_ap) txt = WiFi.localIP().toString();
    else txt = WiFi.softAPIP().toString();

    int padX = 14;
    int currentY = 55;

    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setTextSize(FP);

    if (mode_ap) {
        tft.setCursor(padX, currentY);
        tft.print("Net: " + bruceConfig.wifiAp.ssid + " / " + bruceConfig.wifiAp.pwd);
        currentY += LH * FP + 6;
    }

    tft.setCursor(padX, currentY);
    tft.print("Url: http://" + txt);
    currentY += LH * FP + 6;

    if (mdnsRunning) {
        tft.setCursor(padX, currentY);
        tft.print("Alt: http://eyeofra.local");
        currentY += LH * FP + 6;
    }

    tft.setCursor(padX, currentY);
    tft.print("Usr: " + String(bruceConfig.webUI.user) + " | Pwd: " + String(bruceConfig.webUI.pwd));
    currentY += LH * FP + 6;

    tft.setCursor(padX, currentY);
    tft.print(sdcardMounted ? "SD : Mounted (/EyeOfRa)" : "SD : Not Mounted (LittleFS)");

    tft.setTextColor(TFT_RED, bruceConfig.bgColor);
    tft.setTextSize(FP);
    tft.drawCentreString("Tap ESC to pause/stop WebUI", tftWidth / 2, tftHeight - 2 * LH * FP - 5, 1);

#if defined(HAS_TOUCH)
    TouchFooter();
#endif
}

/**********************************************************************
**  Function: color565ToWebHex
**  convert 565 color to web hex format for theme purposes
**********************************************************************/
String color565ToWebHex(uint16_t color565) {
    // Extract RGB components from 565
    uint8_t r = (color565 >> 11) & 0x1F;
    uint8_t g = (color565 >> 5) & 0x3F;
    uint8_t b = color565 & 0x1F;

    // Scale up to 8 bits
    r = (r << 3) | (r >> 2);
    g = (g << 2) | (g >> 4);
    b = (b << 3) | (b >> 2);

    char hex[8];
    snprintf(hex, sizeof(hex), "#%02X%02X%02X", r, g, b);
    return String(hex);
}

/**********************************************************************
**  Function: serveWebUIFile
**  serves files for WebUI and checks for custom WebUI files
**********************************************************************/
void serveWebUIFile(AsyncWebServerRequest *request, const String &filename, const char *contentType) {
    serveWebUIFile(request, filename, contentType, false, nullptr, 0);
}
void serveWebUIFile(
    AsyncWebServerRequest *request, const String &filename, const char *contentType, bool gzip,
    const uint8_t *originaFile, uint32_t originalFileSize
) {
    AsyncWebServerResponse *response = nullptr;
    FS *fs = NULL;
    String customPath = "";
    // Avoid calling setupSdCard() on every HTTP request (prevents SPI re-init stalls)
    if (sdcardMounted) {
        if (SD.exists("/EyeOfRa/webui/" + filename)) {
            fs = &SD;
            customPath = "/EyeOfRa/webui/" + filename;
        } else if (SD.exists("/EyeOfRaWebUI/" + filename)) {
            fs = &SD;
            customPath = "/EyeOfRaWebUI/" + filename;
        }
    } else if (LittleFS.exists("/EyeOfRa/webui/" + filename)) {
        fs = &LittleFS;
        customPath = "/EyeOfRa/webui/" + filename;
    } else if (LittleFS.exists("/EyeOfRaWebUI/" + filename)) {
        fs = &LittleFS;
        customPath = "/EyeOfRaWebUI/" + filename;
    }
    if (fs) {
        response = request->beginResponse(*fs, customPath, contentType);
    } else {
        if (filename == "theme.css") {
            String css = ":root{--color:" + color565ToWebHex(bruceConfig.priColor) +
                         ";--sec-color:" + color565ToWebHex(bruceConfig.secColor) +
                         ";--background:" + color565ToWebHex(bruceConfig.bgColor) + ";}";
            AsyncWebServerResponse *themeResponse = request->beginResponse(200, "text/css", css);
            themeResponse->addHeader("Cache-Control", "no-cache");
            request->send(themeResponse);
            return;
        }
        response = request->beginResponse(200, String(contentType), originaFile, originalFileSize);
        if (gzip) {
            if (!response->addHeader("Content-Encoding", "gzip")) log_e("Failed to add gzip header");
        }
        if (filename == "index.css" || filename == "index.js") {
            response->addHeader("Cache-Control", "no-cache");
        }
    }
    request->send(response);
}

/**********************************************************************
**  Function: startMdnsResponder
**  Try to start mDNS only if there is enough internal heap available
**********************************************************************/
static bool startMdnsResponder() {
    RAM_LOG("before MDNS");

    if (!MDNS.begin(host)) {
        RAM_LOG("MDNS failed");
        Serial.printf("Error setting up MDNS responder!\n");
        return false;
    }

    RAM_LOG("after MDNS");
    return true;
}

/**********************************************************************
**  Function: configureWebServer
**  configure web server
**********************************************************************/
void configureWebServer() {
    mdnsRunning = startMdnsResponder();
    if (!s_corsHeaderAdded) {
        DefaultHeaders::Instance().addHeader("Access-Control-Allow-Origin", "*");
        s_corsHeaderAdded = true;
    }
    server->onNotFound(notFound);

    // Index
    server->on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
        if (checkUserWebAuth(request, true)) {
            serveWebUIFile(request, "index.html", "text/html", true, index_html, index_html_size);
        }
    });

    // Login
    server->on("/login", HTTP_POST, [](AsyncWebServerRequest *request) {
        if (request->hasParam("username", true) && request->hasParam("password", true)) {
            String username = request->getParam("username", true)->value();
            String password = request->getParam("password", true)->value();

            if (username == bruceConfig.webUI.user && password == bruceConfig.webUI.pwd) {
                String token = generateToken();
                // Register session token BEFORE sending 302 redirect so immediate GET / succeeds
                bruceConfig.addWebUISession(token);
                AsyncWebServerResponse *response = request->beginResponse(302);
                response->addHeader("Location", "/");
                response->addHeader("Set-Cookie", "EOR_SESSION=" + token + "; Path=/; HttpOnly");
                request->send(response);
                return;
            }
        }
        AsyncWebServerResponse *response = request->beginResponse(302);
        response->addHeader("Location", "/?failed");
        request->send(response);
    });

    // Logout
    server->on("/logout", HTTP_GET, [](AsyncWebServerRequest *request) {
        if (request->hasHeader("Cookie")) {
            const AsyncWebHeader *cookie = request->getHeader("Cookie");
            String c = cookie->value();
            int idx = c.indexOf("EOR_SESSION=");
            if (idx != -1) {
                int start = idx + 12;
                int end = c.indexOf(';', start);
                if (end == -1) end = c.length();
                String token = c.substring(start, end);
                bruceConfig.removeWebUISession(token);
            }
        }
        AsyncWebServerResponse *response = request->beginResponse(302);
        response->addHeader("Location", "/?loggedout");
        response->addHeader("Set-Cookie", "EOR_SESSION=0; Path=/; Expires=Thu, 01 Jan 1970 00:00:00 GMT");
        request->send(response);
    });

    // Static files
    server->on("/theme.css", HTTP_GET, [](AsyncWebServerRequest *request) {
        serveWebUIFile(request, "theme.css", "text/css");
    });
    server->on("/index.css", HTTP_GET, [](AsyncWebServerRequest *request) {
        serveWebUIFile(request, "index.css", "text/css", true, index_css, index_css_size);
    });
    server->on("/index.js", HTTP_GET, [](AsyncWebServerRequest *request) {
        serveWebUIFile(request, "index.js", "text/javascript", true, index_js, index_js_size);
    });

    // System Info
    server->on("/systeminfo", HTTP_GET, [](AsyncWebServerRequest *request) {
        if (checkUserWebAuth(request)) {
            char response_body[360];
            const uint64_t LittleFSTotalBytes = LittleFS.totalBytes();
            const uint64_t LittleFSUsedBytes = LittleFS.usedBytes();
            const uint64_t LittleFSFreeBytes =
                LittleFSTotalBytes > LittleFSUsedBytes ? (LittleFSTotalBytes - LittleFSUsedBytes) : 0;
            const uint64_t SDTotalBytes = sdcardMounted ? SD.totalBytes() : 0;
            const uint64_t SDUsedBytes = sdcardMounted ? SD.usedBytes() : 0;
            const uint64_t SDFreeBytes = SDTotalBytes > SDUsedBytes ? (SDTotalBytes - SDUsedBytes) : 0;
            const String tagStr = bruceConfig.boardTag.isEmpty() ? String(DEVICE_NAME) : bruceConfig.boardTag;
            snprintf(
                response_body,
                sizeof(response_body),
                "{\"EOR_VERSION\":\"%s\",\"BOARD_TAG\":\"%s\",\"FREE_HEAP_KB\":%lu,"
                "\"SD\":{\"free\":\"%s\",\"used\":\"%s\",\"total\":\"%s\"},"
                "\"LittleFS\":{\"free\":\"%s\",\"used\":\"%s\",\"total\":\"%s\"}}",
                eye_of_ra::kVersion,
                tagStr.c_str(),
                static_cast<unsigned long>(ESP.getFreeHeap() / 1024),
                humanReadableSize(SDFreeBytes).c_str(),
                humanReadableSize(SDUsedBytes).c_str(),
                humanReadableSize(SDTotalBytes).c_str(),
                humanReadableSize(LittleFSFreeBytes).c_str(),
                humanReadableSize(LittleFSUsedBytes).c_str(),
                humanReadableSize(LittleFSTotalBytes).c_str()
            );
            request->send(200, "application/json", response_body);
        }
    });

    // Get Screen (lazily enables TFT logging only when Navigator is opened)
    server->on("/getscreen", HTTP_GET, [](AsyncWebServerRequest *request) {
        if (checkUserWebAuth(request)) {
            if (s_screenReqBusy) {
                request->send(503, "text/plain", "Screen busy");
                return;
            }
            s_screenReqBusy = true;
            if (!s_screenLoggingActive) {
                tft.setLogging(true);
                s_screenLoggingActive = true;
            }
            const size_t desiredSize = static_cast<size_t>(MAX_LOG_ENTRIES) * MAX_LOG_SIZE + 16;
            if (!gScreenBinBuffer || gScreenBinBufferSize < desiredSize) {
                if (gScreenBinBuffer) {
                    free(gScreenBinBuffer);
                    gScreenBinBuffer = nullptr;
                }
                if (psramFound()) gScreenBinBuffer = static_cast<uint8_t *>(ps_malloc(desiredSize));
                if (!gScreenBinBuffer) gScreenBinBuffer = static_cast<uint8_t *>(malloc(desiredSize));
                if (!gScreenBinBuffer) {
                    gScreenBinBufferSize = 0;
                    s_screenReqBusy = false;
                    request->send(503, "text/plain", "Insufficient memory for screen buffer");
                    return;
                }
                gScreenBinBufferSize = desiredSize;
            }

            size_t binSize = 0;
            tft.getBinLog(gScreenBinBuffer, binSize);
            if (binSize > gScreenBinBufferSize) {
                s_screenReqBusy = false;
                request->send(500, "text/plain", "Screen buffer overflow");
                return;
            }
            AsyncWebServerResponse *resp =
                request->beginResponse(200, "application/octet-stream", (const uint8_t *)gScreenBinBuffer, binSize);
            resp->addHeader("Cache-Control", "no-store");
            request->send(resp);
            s_screenReqBusy = false;
        }
    });

#if defined(HAS_TOUCH)
    // Remote Touch Tap from WebUI Device Navigator canvas
    server->on("/touch", HTTP_POST, [](AsyncWebServerRequest *request) {
        if (!checkUserWebAuth(request)) { return; }
        if (request->hasArg("x") && request->hasArg("y")) {
            const uint16_t tx = static_cast<uint16_t>(max(0L, request->arg("x").toInt()));
            const uint16_t ty = static_cast<uint16_t>(max(0L, request->arg("y").toInt()));
            wakeUpScreen();
            BruceTouchPoint tp{};
            tp.pressed = true;
            tp.x = tx;
            tp.y = ty;
            hal_touch_apply(tp, false);
            vTaskDelay(pdMS_TO_TICKS(90));
            request->send(200, "text/plain", "OK");
        } else {
            request->send(400, "text/plain", "Missing x/y");
        }
    });
#endif

    // Rename file or folder
    server->on("/rename", HTTP_POST, [](AsyncWebServerRequest *request) {
        if (checkUserWebAuth(request)) {
            if (request->hasArg("fileName") && request->hasArg("filePath")) {
                String fs = request->arg("fs");
                String fileName = request->arg("fileName");
                String filePath = request->arg("filePath");
                String filePath2 = filePath.substring(0, filePath.lastIndexOf('/') + 1) + fileName;
                if (fs == "SD") {
                    if (!sdcardMounted) {
                        request->send(503, "text/plain", "SD card not mounted");
                        return;
                    }
                    if (SD.rename(filePath, filePath2))
                        request->send(200, "text/plain", filePath + " renamed to " + filePath2);
                    else request->send(200, "text/plain", "Fail renaming file.");
                } else {
                    if (LittleFS.rename(filePath, filePath2))
                        request->send(200, "text/plain", filePath + " renamed to " + filePath2);
                    else request->send(200, "text/plain", "Fail renaming file.");
                }
            }
        }
    });

    // Route to send a generic command (Tasmota compatible API)
    // https://tasmota.github.io/docs/Commands/#with-web-requests
    server->on("/cm", HTTP_POST, [](AsyncWebServerRequest *request) {
        if (!checkUserWebAuth(request)) { return; }
        if (request->hasArg("cmnd")) {
            String cmnd = request->arg("cmnd");
            if (cmnd.startsWith("nav")) {
                volatile bool *var = &SelPress;
                if (cmnd.startsWith("nav sel")) var = &SelPress;
                else if (cmnd.startsWith("nav esc")) var = &EscPress;
                else if (cmnd.startsWith("nav up")) var = &UpPress;
                else if (cmnd.startsWith("nav down")) var = &DownPress;
                else if (cmnd.startsWith("nav nextpage")) var = &NextPagePress;
                else if (cmnd.startsWith("nav prevpage")) var = &PrevPagePress;
                else if (cmnd.startsWith("nav next")) var = &NextPress;
                else if (cmnd.startsWith("nav prev")) var = &PrevPress;

                int time = 10;
                if (cmnd.endsWith("0")) time = cmnd.substring(cmnd.lastIndexOf(' ')).toInt();
                const uint32_t tmp = millis() + static_cast<uint32_t>(time);
                do {
                    AnyKeyPress = true;
                    SerialCmdPress = true;
                    *var = true;
                    vTaskDelay(pdMS_TO_TICKS(LongPress ? 50 : 85));
                } while (millis() < tmp);
                request->send(200, "text/plain", "command " + cmnd + " success");
            } else {
                if (parseSerialCommand(cmnd, false)) {
                    request->send(200, "text/plain", "command " + cmnd + " queued");
                } else {
                    request->send(400, "text/plain", "command failed, check the serial log for details");
                }
            }
        } else {
            request->send(400, "text/plain", "http request missing required arg: cmnd");
        }
    });

    // Reboot device
    server->on("/reboot", HTTP_GET, [](AsyncWebServerRequest *request) {
        if (checkUserWebAuth(request)) { ESP.restart(); }
    });

    // List files
    server->on("/listfiles", HTTP_GET, [](AsyncWebServerRequest *request) {
        if (checkUserWebAuth(request)) {
            String folder = "/";
            if (request->hasArg("folder")) { folder = request->arg("folder"); }
            if (strcmp(request->arg("fs").c_str(), "SD") == 0) {
                if (!sdcardMounted) {
                    request->send(200, "text/plain", "pa:" + folder + ":0\n");
                } else {
                    request->send(200, "text/plain", listFiles(SD, folder));
                }
            } else {
                request->send(200, "text/plain", listFiles(LittleFS, folder));
            }
        }
    });

    // Download, create folder and delete
    server->on("/file", HTTP_GET, [](AsyncWebServerRequest *request) {
        if (checkUserWebAuth(request)) {
            if (request->hasArg("name") && request->hasArg("action")) {
                String fileName = request->arg("name").c_str();
                String fileAction = request->arg("action").c_str();
                String fileSys = request->arg("fs").c_str();
                bool useSD = false;
                if (fileSys == "SD") useSD = true;

                FS *fs;
                if (useSD) {
                    if (!sdcardMounted) {
                        request->send(503, "text/plain", "ERROR: SD card not mounted");
                        return;
                    }
                    fs = &SD;
                } else fs = &LittleFS;

                log_i("filename: %s\n", fileName.c_str());
                log_i("fileAction: %s\n", fileAction.c_str());

                if (!fs->exists(fileName)) {
                    if (strcmp(fileAction.c_str(), "create") == 0) {
                        if (fs->mkdir(fileName)) {
                            request->send(200, "text/plain", "Created new folder: " + String(fileName));
                        } else {
                            request->send(200, "text/plain", "FAIL creating folder: " + String(fileName));
                        }
                    } else if (strcmp(fileAction.c_str(), "createfile") == 0) {
                        File newFile = fs->open(fileName, FILE_WRITE, true);
                        if (newFile) {
                            newFile.close();
                            request->send(200, "text/plain", "Created new file: " + String(fileName));
                        } else {
                            request->send(200, "text/plain", "FAIL creating file: " + String(fileName));
                        }
                    } else request->send(400, "text/plain", "ERROR: file does not exist");

                } else {
                    if (strcmp(fileAction.c_str(), "download") == 0) {
                        request->send(*fs, fileName, "application/octet-stream", true);
                    } else if (strcmp(fileAction.c_str(), "image") == 0) {
                        String extension = fileName.substring(fileName.lastIndexOf('.') + 1);
                        // https://www.iana.org/assignments/media-types/media-types.xhtml#image
                        if (extension == "jpg") extension = "jpeg"; // www.rfc-editor.org/rfc/rfc2046.html
                        request->send(*fs, fileName, "image/" + extension);
                    } else if (strcmp(fileAction.c_str(), "delete") == 0) {
                        if (deleteFromSd(*fs, fileName)) {
                            request->send(200, "text/plain", "Deleted : " + String(fileName));
                        } else {
                            request->send(200, "text/plain", "FAIL deleting: " + String(fileName));
                        }
                    } else if (strcmp(fileAction.c_str(), "create") == 0) {
                        if (fs->mkdir(fileName)) {
                            request->send(200, "text/plain", "Created new folder: " + String(fileName));
                        } else {
                            request->send(200, "text/plain", "FAIL creating folder: " + String(fileName));
                        }
                    } else if (strcmp(fileAction.c_str(), "createfile") == 0) {
                        File newFile = fs->open(fileName, FILE_WRITE, true);
                        if (newFile) {
                            newFile.close();
                            request->send(200, "text/plain", "Created new file: " + String(fileName));
                        } else {
                            request->send(200, "text/plain", "FAIL creating file: " + String(fileName));
                        }

                    } else if (strcmp(fileAction.c_str(), "edit") == 0) {
                        File editFile = fs->open(fileName, FILE_READ);
                        if (editFile) {
                            String fileContent = editFile.readString();
                            request->send(200, "text/plain", fileContent);
                            editFile.close();
                        } else {
                            request->send(500, "text/plain", "Failed to open file for reading");
                        }

                    } else {
                        request->send(400, "text/plain", "ERROR: invalid action param supplied");
                    }
                }
            } else {
                request->send(400, "text/plain", "ERROR: name and action params required");
            }
        }
    });

    // Edit file
    server->on("/edit", HTTP_POST, [](AsyncWebServerRequest *request) {
        if (checkUserWebAuth(request)) {
            if (request->hasArg("name") && request->hasArg("content") && request->hasArg("fs")) {
                String fileName = request->arg("name");
                String fileContent = request->arg("content");
                bool useSD = false;

                if (strcmp(request->arg("fs").c_str(), "SD") == 0) { useSD = true; }

                fs::FS *fs = useSD ? (fs::FS *)&SD : (fs::FS *)&LittleFS;
                String fsType = useSD ? "SD" : "LittleFS";

                if (useSD) {              // LittleFS is already mounted
                    if (!setupSdCard()) { // only tries to mount SD if editting on SD
                        request->send(500, "text/plain", "Failed to initialize file system: " + fsType);
                        return;
                    }
                }

                File editFile = fs->open(fileName, FILE_WRITE);
                if (editFile) {
                    if (editFile.write((const uint8_t *)fileContent.c_str(), fileContent.length())) {
                        request->send(200, "text/plain", "File edited: " + fileName);
                    } else {
                        request->send(500, "text/plain", "Failed to write to file: " + fileName);
                    }
                    editFile.close();
                } else {
                    request->send(500, "text/plain", "Failed to open file for writing: " + fileName);
                }

            } else {
                request->send(400, "text/plain", "ERROR: name, content, and fs parameters required");
            }
        }
    });

    // File upload
    server->on(
        "/upload",
        HTTP_POST,
        [](AsyncWebServerRequest *request) { request->send(200, "text/plain", "File upload completed"); },
        handleUpload
    );

    // Wi-Fi / WebUI credential configuration
    server->on("/wifi", HTTP_GET, [](AsyncWebServerRequest *request) {
        if (checkUserWebAuth(request)) {
            if (request->hasArg("usr") && request->hasArg("pwd")) {
                // Store Strings by value before passing .c_str() to avoid dangling pointers
                String usr = request->arg("usr");
                String pwd = request->arg("pwd");
                bruceConfig.setWebUICreds(usr.c_str(), pwd.c_str());
                request->send(200, "text/plain", "User: " + usr + " configured with password: " + pwd);
            }
        }
    });
    server->begin();
    Serial.println("Webserver started");
}

/**********************************************************************
**  Function: startWebUi
**  Start the WebUI
**********************************************************************/
void startWebUi(bool mode_ap) {
    bool keepWifiConnected = false;
    const wifi_mode_t curMode = WiFi.getMode();
    const bool apAlreadyRunning = (curMode == WIFI_MODE_AP || curMode == WIFI_MODE_APSTA);
    const bool alreadyReady = mode_ap ? apAlreadyRunning : WiFi.isConnected();

    if (!alreadyReady) {
        bool connected = mode_ap ? wifiConnectMenu(WIFI_AP) : wifiConnectMenu(WIFI_STA);
        if (!connected) {
            return;
        }
    } else {
        keepWifiConnected = true;
    }

    if (!server) {
        Serial.println("Configuring Webserver ...");
        if (psramFound()) server = (AsyncWebServer *)ps_malloc(sizeof(AsyncWebServer));
        else server = (AsyncWebServer *)malloc(sizeof(AsyncWebServer));

        if (!server) {
            displayError("Low RAM for WebUI", true);
            if (!keepWifiConnected) { wifiDisconnect(); }
            return;
        }

        new (server) AsyncWebServer(default_webserverporthttp);
        configureWebServer();
        isWebUIActive = true;
    }
    drawWebUiScreen(mode_ap);

    delay(150);
    check(EscPress);
    while (!check(EscPress)) {
        vTaskDelay(pdMS_TO_TICKS(40));
    }

    bool closeServer = false;
    std::vector<Option> exitOpts = {
        {"Run in Background", []() {}                               },
        {"Stop & Exit WebUI", [&closeServer]() { closeServer = true; }},
    };
    loopOptions(exitOpts, MENU_TYPE_SUBMENU, "WebUI");

    if (closeServer) {
        stopWebUi();
        vTaskDelay(pdMS_TO_TICKS(100));
        if (!keepWifiConnected) { wifiDisconnect(); }
    }
}
