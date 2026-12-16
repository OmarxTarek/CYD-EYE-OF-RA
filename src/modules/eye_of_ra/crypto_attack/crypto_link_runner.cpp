#include "crypto_link_runner.h"

#include "eye_ra_espnow.h"
#include "eye_ra_protocol.h"
#include "eye_ra_sniffer.h"

#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/scrollableTextArea.h"
#include "core/spectrum_plot.h"
#include "core/utils.h"

#include <Arduino.h>
#include <WiFi.h>
#include <globals.h>
#include <stdio.h>
#include <string.h>

namespace eye_of_ra {

namespace {

uint8_t s_labChannel = EYE_RA_DEFAULT_CHANNEL;
CipherSuite s_txSuite = CipherSuite::AES_256_GCM;
uint8_t s_txSenderId = 1;
bool s_txTamper = false;
String s_txMessage = "Hello from CYD1";
EyeRaFrame s_lastTxFrame = {};
bool s_hasLastTxFrame = false;

uint8_t nextLabChannel(uint8_t current) {
    if (current == 6) return 1;
    if (current == 1) return 11;
    return 6;
}

CipherSuite nextCipherSuite(CipherSuite current) {
    switch (current) {
        case CipherSuite::PLAIN: return CipherSuite::WEAK_XOR;
        case CipherSuite::WEAK_XOR: return CipherSuite::AES_256_GCM;
        case CipherSuite::AES_256_GCM: return CipherSuite::RSA_1024_OAEP;
        case CipherSuite::RSA_1024_OAEP: return CipherSuite::HYBRID_RSA_AES;
        case CipherSuite::HYBRID_RSA_AES:
        default: return CipherSuite::PLAIN;
    }
}

uint16_t statusBannerColor(TagVerifyState state, CipherSuite suite) {
    if (state == TagVerifyState::INVALID_TAMPERED) return SpectrumPlot::alertColor();
    if (state == TagVerifyState::LOCKED_NO_KEY) return TFT_ORANGE;
    if (state == TagVerifyState::VALID) return TFT_GREEN;
    if (suite == CipherSuite::PLAIN) return TFT_YELLOW;
    return bruceConfig.priColor;
}

void drawTopRightExitHint() {
#if defined(HAS_TOUCH)
    const int escX = tftWidth - BORDER_OFFSET_FROM_SCREEN_EDGE - 34;
    const int escY = BORDER_PAD_Y + 2;
    tft.setTextSize(FP);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.drawString("[ESC]", escX, escY, 1);
#endif
}

void drawWrappedBoxLine(int x, int y, int maxChars, const String &text, uint16_t fg, uint16_t bg) {
    tft.fillRect(x, y, maxChars * LW * FP, LH * FP + 2, bg);
    tft.setTextSize(FP);
    tft.setTextColor(fg, bg);
    if (static_cast<int>(text.length()) > maxChars) {
        tft.drawString(text.substring(0, maxChars), x, y, 1);
    } else {
        tft.drawString(text, x, y, 1);
    }
}

void showScrollableModal(ScrollableTextArea &area) {
    area.draw(true);
    check(SelPress);
    check(EscPress);
    while (!returnToMenu) {
        if (check(SelPress) || check(EscPress)) break;
        if (check(PrevPress) || check(UpPress)) area.scrollUp();
        else if (check(NextPress) || check(DownPress)) area.scrollDown();
        area.draw(false);
        vTaskDelay(pdMS_TO_TICKS(15));
    }
    check(SelPress);
    check(EscPress);
}

void showDecodedDetailModal(const char *title, const EyeRaDecodedRecord &rec) {
    ScrollableTextArea area(title);
    area.addLine("Sender ID: CYD #" + String(rec.sender_id));
    area.addLine("Sender MAC: " + String(rec.sender_mac_str));
    area.addLine("Seq #: " + String(rec.seq));
    area.addLine("RSSI: " + String(rec.rssi) + " dBm");
    area.addLine("Suite: " + String(cipherSuiteName(rec.suite)));
    area.addLine("Status: " + String(rec.status_banner));
    area.addLine("Tag Valid: " + String(rec.tag_valid ? "true" : "false"));
    area.addLine("Len: " + String(rec.ciphertext_len) + " bytes");
    area.addLine("Cipher Hex: " + String(rec.cipher_hex));
    if (rec.decrypted_text[0] != '\0') {
        area.addLine("Plaintext: " + String(rec.decrypted_text));
    } else if (rec.tag_state == TagVerifyState::LOCKED_NO_KEY) {
        area.addLine("Plaintext: <LOCKED - Enable PSK>");
    } else if (rec.tag_state == TagVerifyState::INVALID_TAMPERED) {
        area.addLine("Plaintext: <REJECTED - GCM Tag Failed>");
    }
    showScrollableModal(area);
}

void renderLiveRecordCard(
    const char *screenTitle,
    const String &topBar,
    bool hasRecord,
    const EyeRaDecodedRecord &rec,
    const char *footerHint
) {
    drawMainBorderWithTitle(screenTitle);
    drawTopRightExitHint();

    const int leftX = BORDER_OFFSET_FROM_SCREEN_EDGE + 5;
    const int innerW = tftWidth - 2 * leftX;
    const int maxChars = innerW / (LW * FP);
    int y = BORDER_PAD_Y + 8 * FM + 6;

    drawWrappedBoxLine(leftX, y, maxChars, topBar, bruceConfig.priColor, bruceConfig.bgColor);
    y += LH * FP + 4;
    tft.drawFastHLine(leftX, y, innerW, bruceConfig.priColor);
    y += 5;

    if (!hasRecord) {
        drawWrappedBoxLine(
            leftX,
            y + 12,
            maxChars,
            "Waiting for EYE_RA_MAGIC (0x5241)...",
            bruceConfig.priColor,
            bruceConfig.bgColor
        );
        drawWrappedBoxLine(
            leftX,
            y + 26,
            maxChars,
            "100% non-0x5241 Wi-Fi frames ignored.",
            bruceConfig.priColor,
            bruceConfig.bgColor
        );
    } else {
        String srcLine = "ID#" + String(rec.sender_id) + " " + String(rec.sender_mac_str) + " #" +
                         String(rec.seq) + " " + String(rec.rssi) + "dB";
        drawWrappedBoxLine(leftX, y, maxChars, srcLine, bruceConfig.priColor, bruceConfig.bgColor);
        y += LH * FP + 4;

        String suiteLine =
            "Suite: " + String(cipherSuiteName(rec.suite)) + " (" + String(rec.ciphertext_len) + "B)";
        drawWrappedBoxLine(leftX, y, maxChars, suiteLine, bruceConfig.priColor, bruceConfig.bgColor);
        y += LH * FP + 5;

        const uint16_t badgeColor = statusBannerColor(rec.tag_state, rec.suite);
        tft.fillRoundRect(leftX, y, innerW, LH * FP + 6, 3, badgeColor);
        tft.setTextSize(FP);
        tft.setTextColor(TFT_BLACK, badgeColor);
        tft.drawCentreString(rec.status_banner, leftX + innerW / 2, y + 3, 1);
        y += LH * FP + 11;

        String hexPreview = "HEX: " + String(rec.cipher_hex);
        drawWrappedBoxLine(leftX, y, maxChars, hexPreview, bruceConfig.priColor, bruceConfig.bgColor);
        y += LH * FP + 5;

        String msgLine1;
        String msgLine2;
        if (rec.tag_state == TagVerifyState::LOCKED_NO_KEY) {
            msgLine1 = "TXT: <Ciphertext Locked - Tap SEL for Key>";
        } else if (rec.tag_state == TagVerifyState::INVALID_TAMPERED) {
            msgLine1 = "TXT: <DROPPED - AES-GCM Tag Mismatch!>";
        } else {
            String fullTxt = "TXT: " + String(rec.decrypted_text);
            if (static_cast<int>(fullTxt.length()) > maxChars) {
                msgLine1 = fullTxt.substring(0, maxChars);
                msgLine2 = fullTxt.substring(maxChars);
            } else {
                msgLine1 = fullTxt;
            }
        }
        drawWrappedBoxLine(leftX, y, maxChars, msgLine1, bruceConfig.priColor, bruceConfig.bgColor);
        y += LH * FP + 3;
        if (!msgLine2.isEmpty()) {
            drawWrappedBoxLine(leftX, y, maxChars, msgLine2, bruceConfig.priColor, bruceConfig.bgColor);
        }
    }

    const int footY = tftHeight - LH * FP - 5;
    if (footY > y) {
        tft.drawFastHLine(leftX, footY - 3, innerW, bruceConfig.priColor);
        drawWrappedBoxLine(leftX, footY, maxChars, footerHint, bruceConfig.priColor, bruceConfig.bgColor);
    }
}

void showLocalIdentityInfo() {
    WiFi.mode(WIFI_STA);
    String mac = WiFi.macAddress();
    char pskHex[17] = {0};
    bytesToHexLower(getActiveLabPsk(), 8, pskHex, sizeof(pskHex));

    ScrollableTextArea info("3-CYD NODE INFO");
    info.addLine("Magic Filter: 0x5241 ('RA')");
    info.addLine("Channel: " + String(s_labChannel));
    info.addLine("STA MAC: " + mac);
    info.addLine("Passphrase: " + String(getLabPassphrase()));
    info.addLine("PSK SHA256[0..7]: " + String(pskHex) + "...");
    info.addLine("SD Mounted: " + String(sdcardMounted ? "YES" : "NO"));
    showScrollableModal(info);
}

void showTxStatsScreen() {
    EspNowStats st = getEspNowStats();
    ScrollableTextArea info("CYD#1 TX STATS");
    info.addLine("Channel: " + String(s_labChannel));
    info.addLine("TX Attempts: " + String(st.tx_attempts));
    info.addLine("MAC ACK/Sent: " + String(st.tx_delivered));
    info.addLine("Next Seq #: " + String(st.next_seq));
    if (s_hasLastTxFrame) {
        char nonceHex[EYE_RA_NONCE_LEN * 2 + 1] = {0};
        char tagHex[EYE_RA_TAG_LEN * 2 + 1] = {0};
        char ctHex[EYE_RA_MAX_CIPHERTEXT * 2 + 1] = {0};
        bytesToHexLower(s_lastTxFrame.header.nonce, EYE_RA_NONCE_LEN, nonceHex, sizeof(nonceHex));
        bytesToHexLower(s_lastTxFrame.tag, EYE_RA_TAG_LEN, tagHex, sizeof(tagHex));
        bytesToHexLower(
            s_lastTxFrame.ciphertext,
            s_lastTxFrame.header.ciphertext_len,
            ctHex,
            sizeof(ctHex)
        );
        info.addLine("Last Seq: #" + String(s_lastTxFrame.header.msg_seq));
        info.addLine(
            "Last Suite: " +
            String(cipherSuiteName(static_cast<CipherSuite>(s_lastTxFrame.header.suite_id)))
        );
        info.addLine("Nonce: " + String(nonceHex));
        info.addLine("Cipher Hex: " + String(ctHex));
        info.addLine("GCM Tag: " + String(tagHex));
    }
    showScrollableModal(info);
}

} // namespace

void runSenderTxMenu() {
    returnToMenu = false;

    if (!startEspNowTransport(s_labChannel)) {
        displayError("ESP-NOW init failed", true);
        return;
    }

    int menuIdx = 0;
    while (!returnToMenu) {
        bool exitSubmenu = false;
        options.clear();

        String preview = s_txMessage;
        if (preview.length() > 12) preview = preview.substring(0, 12) + "..";
        String sendNowLbl = "[Send] " + preview;
        options.push_back({sendNowLbl.c_str(), [&]() {
                               uint16_t seq = 0;
                               if (sendEspNowLabMessage(
                                       s_txSuite,
                                       s_txSenderId,
                                       s_txMessage.c_str(),
                                       s_txTamper,
                                       &seq,
                                       &s_lastTxFrame
                                   )) {
                                   s_hasLastTxFrame = true;
                                   String banner = "Sent #" + String(seq) + " (" +
                                                   String(cipherSuiteName(s_txSuite)) + ")";
                                   displaySuccess(banner, false);
                                   vTaskDelay(pdMS_TO_TICKS(450));
                               } else {
                                   displayError("ESP-NOW TX failed", true);
                               }
                           }});

        options.push_back({"Send 5x Burst (QA)", [&]() {
                               int okCount = 0;
                               uint16_t lastSeq = 0;
                               for (int i = 1; i <= 5; ++i) {
                                   String burstMsg = s_txMessage + " [" + String(i) + "/5]";
                                   if (sendEspNowLabMessage(
                                           s_txSuite,
                                           s_txSenderId,
                                           burstMsg.c_str(),
                                           s_txTamper,
                                           &lastSeq,
                                           &s_lastTxFrame
                                       )) {
                                       s_hasLastTxFrame = true;
                                       okCount++;
                                   }
                                   vTaskDelay(pdMS_TO_TICKS(120));
                               }
                               displayInfo(
                                   "Burst " + String(okCount) + "/5 (#" + String(lastSeq) + ")", true
                               );
                           }});

        String suiteLbl = "Suite: " + String(cipherSuiteName(s_txSuite));
        options.push_back({suiteLbl.c_str(), [&]() { s_txSuite = nextCipherSuite(s_txSuite); }});

        String tamperLbl = String("Tamper Bit: ") + (s_txTamper ? "ON (Flip 1b)" : "OFF");
        options.push_back({tamperLbl.c_str(), [&]() { s_txTamper = !s_txTamper; }});

        options.push_back({"Edit Message", [&]() {
                               String edited = keyboard(s_txMessage, EYE_RA_MAX_CIPHERTEXT, "Lab TX Message:");
                               if (edited != "\x1B" && edited.length() > 0) { s_txMessage = edited; }
                           }});

        String nodeLbl = "Sender ID: CYD #" + String(s_txSenderId);
        options.push_back({nodeLbl.c_str(), [&]() { s_txSenderId = (s_txSenderId == 1) ? 2 : 1; }});

        options.push_back({"TX Frame Details", [&]() { showTxStatsScreen(); }});
        options.push_back({"Back", [&]() { exitSubmenu = true; }});

        menuIdx = loopOptions(options, MENU_TYPE_SUBMENU, "CYD#1 ESP-NOW TX", menuIdx);
        options.clear();
        if (exitSubmenu || menuIdx < 0) break;
    }

    stopEspNowTransport();
}

void runReceiverRxScreen() {
    returnToMenu = false;

    if (!startEspNowTransport(s_labChannel)) {
        displayError("ESP-NOW RX init failed", true);
        return;
    }

    bool pskEnabled = true;
    bool hasRecord = false;
    bool hasRawFrame = false;
    EyeRaFrame lastFrame = {};
    EyeRaDecodedRecord lastRecord = {};
    bool needRedraw = true;
    uint32_t lastStatsValid = 0;

    while (!returnToMenu) {
        if (check(EscPress)) break;

        if (check(SelPress)) {
            pskEnabled = !pskEnabled;
            if (hasRawFrame) {
                decodeFrame(
                    lastFrame,
                    lastRecord.sender_mac,
                    lastRecord.rssi,
                    lastRecord.timestamp_ms,
                    pskEnabled,
                    getActiveLabPsk(),
                    lastRecord
                );
            }
            needRedraw = true;
        }

        if ((check(NextPress) || check(UpPress)) && hasRecord) {
            showDecodedDetailModal("CYD#2 RX PACKET", lastRecord);
            needRedraw = true;
        }

        EyeRaDecodedRecord incoming = {};
        EyeRaFrame rawIncoming = {};
        while (pollEspNowReceived(pskEnabled, incoming, &rawIncoming)) {
            lastRecord = incoming;
            lastFrame = rawIncoming;
            hasRecord = true;
            hasRawFrame = true;
            needRedraw = true;
        }

        EspNowStats st = getEspNowStats();
        if (st.rx_valid_frames != lastStatsValid) {
            lastStatsValid = st.rx_valid_frames;
            needRedraw = true;
        }

        if (needRedraw) {
            String topBar = "CH" + String(s_labChannel) + " | KEY:" + (pskEnabled ? "ON" : "OFF") +
                            " | RX:" + String(st.rx_valid_frames) + " | Drop:" +
                            String(st.rx_dropped_frames);
            renderLiveRecordCard(
                "CYD#2 ESP-NOW RX",
                topBar,
                hasRecord,
                lastRecord,
                "[SEL:Key ON/OFF] [NEXT:Inspect] [ESC:Exit]"
            );
            needRedraw = false;
        }

        vTaskDelay(pdMS_TO_TICKS(25));
    }

    stopEspNowTransport();
}

void runPassiveSnifferScreen() {
    returnToMenu = false;

    // Start with Key OFF initially per docs/EXHIBITION_CHECKLIST.md Step B -> Step C demo flow.
    setSnifferPskEnabled(false);
    if (!startPassiveLabSniffer(s_labChannel)) {
        displayError("Sniffer init failed", true);
        return;
    }

    bool hasRecord = false;
    EyeRaDecodedRecord lastRecord = {};
    bool needRedraw = true;
    uint32_t lastTelemetryTick = 0;
    uint32_t lastIgnoredShown = 0;

    while (!returnToMenu) {
        if (check(EscPress)) break;

        // SEL toggles Authorized Lab PSK OFF <-> ON and live-decrypts the captured buffer!
        if (check(SelPress)) {
            const bool nowEnabled = !isSnifferPskEnabled();
            setSnifferPskEnabled(nowEnabled);
            if (hasLastSniffedFrame()) {
                if (redecodeLastSniffedFrame(lastRecord, false, nowEnabled)) { hasRecord = true; }
            }
            needRedraw = true;
        }

        // PREV simulates 1-bit ciphertext tamper on captured buffer to demonstrate GCM tag rejection.
        if ((check(PrevPress) || check(DownPress)) && hasLastSniffedFrame()) {
            if (redecodeLastSniffedFrame(lastRecord, true, false)) {
                hasRecord = true;
                needRedraw = true;
            }
        }

        // NEXT opens full scrollable packet & hex inspector.
        if ((check(NextPress) || check(UpPress)) && hasRecord) {
            showDecodedDetailModal("CYD#3 0x5241 CAPTURE", lastRecord);
            needRedraw = true;
        }

        EyeRaDecodedRecord sniffed = {};
        while (pollSniffedLabFrame(sniffed)) {
            lastRecord = sniffed;
            hasRecord = true;
            needRedraw = true;
        }

        SnifferStats st = getPassiveSnifferStats();
        if (!needRedraw && (millis() - lastTelemetryTick >= 750) &&
            st.non_lab_ignored != lastIgnoredShown) {
            lastTelemetryTick = millis();
            lastIgnoredShown = st.non_lab_ignored;
            // Refresh only the top telemetry line so ignored non-0x5241 counter updates smoothly.
            const int leftX = BORDER_OFFSET_FROM_SCREEN_EDGE + 5;
            const int maxChars = (tftWidth - 2 * leftX) / (LW * FP);
            const int topY = BORDER_PAD_Y + 8 * FM + 6;
            String topBar = "CH" + String(st.channel) + " KEY:" + (st.psk_enabled ? "ON" : "OFF") +
                            " RA:" + String(st.lab_frames_captured) + " Ign:" +
                            String(st.non_lab_ignored) + (sdcardMounted ? " SD" : "");
            drawWrappedBoxLine(leftX, topY, maxChars, topBar, bruceConfig.priColor, bruceConfig.bgColor);
        }

        if (needRedraw) {
            lastTelemetryTick = millis();
            lastIgnoredShown = st.non_lab_ignored;
            String topBar = "CH" + String(st.channel) + " KEY:" + (st.psk_enabled ? "ON" : "OFF") +
                            " RA:" + String(st.lab_frames_captured) + " Ign:" +
                            String(st.non_lab_ignored) + (sdcardMounted ? " SD" : "");
            renderLiveRecordCard(
                "CYD#3 0x5241 SNIFFER",
                topBar,
                hasRecord,
                lastRecord,
                "[PREV:Tamper] [SEL:Key] [NEXT:Hex] [ESC]"
            );
            needRedraw = false;
        }

        vTaskDelay(pdMS_TO_TICKS(25));
    }

    stopPassiveLabSniffer();
}

void cryptoLinkMenu() {
    returnToMenu = false;
    int menuIdx = 0;

    while (!returnToMenu) {
        bool exitMenu = false;
        options.clear();

        options.push_back({"CYD #1: Sender (TX)", []() { runSenderTxMenu(); }});
        options.push_back({"CYD #2: Receiver (RX)", []() { runReceiverRxScreen(); }});
        options.push_back({"CYD #3: Sniffer (0x5241)", []() { runPassiveSnifferScreen(); }});

        String chLbl = "Lab Channel: " + String(s_labChannel);
        options.push_back({chLbl.c_str(), []() { s_labChannel = nextLabChannel(s_labChannel); }});

        options.push_back({"Set Lab Passphrase", []() {
                               String nextPass = keyboard(String(getLabPassphrase()), 63, "Lab Passphrase:");
                               if (nextPass != "\x1B" && nextPass.length() > 0) {
                                   if (setLabPassphrase(nextPass.c_str())) {
                                       displaySuccess("SHA-256 PSK Updated", true);
                                   }
                               }
                           }});

        options.push_back({"Node MAC & PSK Info", []() { showLocalIdentityInfo(); }});
        options.push_back({"Back", [&]() { exitMenu = true; }});
        addOptionToMainMenu();

        menuIdx = loopOptions(options, MENU_TYPE_SUBMENU, "3-CYD Crypto Link", menuIdx);
        options.clear();
        if (exitMenu || menuIdx < 0) break;
    }
}

} // namespace eye_of_ra
