#include "modules/eye_of_ra/ui/crypto_link_view.h"

#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/utils.h"
#include "modules/eye_of_ra/crypto_attack/eye_ra_crypto.h"
#include "modules/eye_of_ra/crypto_attack/eye_ra_protocol.h"
#include "modules/eye_of_ra/crypto_attack/eye_ra_transceiver.h"
#include "modules/eye_of_ra/eye_of_ra.h"
#include <Arduino.h>
#include <globals.h>
#include <memory>
#include <string.h>

namespace eye_of_ra {

namespace {

constexpr uint16_t kColorGreenOk = 0x07E0;
constexpr uint16_t kColorAmberLock = 0xFD20;
constexpr uint16_t kColorRedAlert = 0xF800;

uint16_t trxScale565(uint16_t c, uint8_t num, uint8_t den) {
    uint16_t r = (((c >> 11) & 0x1F) * num) / den;
    uint16_t g = (((c >> 5) & 0x3F) * num) / den;
    uint16_t b = ((c & 0x1F) * num) / den;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

uint16_t trxSoft565(uint16_t c) {
    uint16_t r = min<uint16_t>(0x1F, ((c >> 11) & 0x1F) + 6);
    uint16_t g = min<uint16_t>(0x3F, ((c >> 5) & 0x3F) + 12);
    uint16_t b = min<uint16_t>(0x1F, (c & 0x1F) + 6);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

constexpr const char *kPresetMessages[] = {
    "EyeOfRa Lab Ping",
    "Secret Key: 4291",
    "AXIS Demo Ready!",
    "Hello from CYD!",
};
constexpr size_t kPresetCount = sizeof(kPresetMessages) / sizeof(kPresetMessages[0]);

struct TouchRect {
    int x;
    int y;
    int w;
    int h;

    bool contains(int px, int py, int pad = 2) const {
        return px >= (x - pad) && px <= (x + w + pad) && py >= (y - pad) && py <= (y + h + pad);
    }
};

enum ControlId : int {
    CTRL_NODE = 0,
    CTRL_SUITE = 1,
    CTRL_KEY = 2,
    CTRL_LOOP = 3,
    CTRL_MSG = 4,
    CTRL_EDIT = 5,
    CTRL_TAMPER = 6,
    CTRL_SEND = 7,
    CTRL_EXIT = 8,
    CTRL_COUNT = 9,
};

const char *shortSuiteLabel(CipherSuite s) {
    switch (s) {
        case CipherSuite::PLAIN: return "PLAIN";
        case CipherSuite::WEAK_XOR: return "WEAK-XOR";
        case CipherSuite::RSA_1024_OAEP: return "RSA-1024";
        case CipherSuite::HYBRID_RSA_AES: return "RSA+AES";
        case CipherSuite::AES_256_GCM:
        default: return "AES-GCM";
    }
}

uint16_t badgeColorForStatus(FrameDecryptStatus st) {
    if (isAuthenticatedDecryptOk(st)) { return kColorGreenOk; }
    switch (st) {
        case FrameDecryptStatus::OK_PLAIN:
        case FrameDecryptStatus::OK_WEAK_XOR: return kColorYellow;
        case FrameDecryptStatus::LOCKED_NO_KEY: return kColorAmberLock;
        case FrameDecryptStatus::TAG_INVALID:
        case FrameDecryptStatus::MALFORMED:
        default: return kColorRedAlert;
    }
}

String truncateText(const String &s, int maxChars) {
    if (maxChars <= 3 || static_cast<int>(s.length()) <= maxChars) { return s; }
    return s.substring(0, maxChars - 2) + "..";
}

void drawPillButton(
    const TouchRect &r,
    const String &label,
    bool focused,
    bool primaryFill,
    uint16_t accentColor
) {
    const uint16_t bg = bruceConfig.bgColor;

    if (primaryFill) {
        tft.fillRoundRect(r.x, r.y, r.w, r.h, 3, accentColor);
        if (focused) { tft.drawRoundRect(r.x, r.y, r.w, r.h, 3, 0xFFFF); }
        tft.setTextColor(bg, accentColor);
    } else {
        tft.fillRoundRect(r.x, r.y, r.w, r.h, 3, bg);
        tft.drawRoundRect(r.x, r.y, r.w, r.h, 3, focused ? 0xFFFF : accentColor);
        tft.setTextColor(focused ? 0xFFFF : accentColor, bg);
    }

    tft.setTextSize(FP);
    const int maxChars = (r.w - 6) / LW;
    tft.drawCentreString(truncateText(label, maxChars), r.x + r.w / 2, r.y + (r.h - 8) / 2, 1);
}

struct ViewState {
    String currentMsg = kPresetMessages[0];
    size_t presetIdx = 0;
    int focusedCtrl = CTRL_SEND;

    bool hasTx = false;
    uint16_t lastTxSeq = 0;
    CipherSuite lastTxSuite = CipherSuite::AES_256_GCM;
    size_t lastTxWireBytes = 0;
    bool lastTxTampered = false;

    bool hasRx = false;
    bool lastRxWasSelf = false;
    EyeRaCaptureRecord lastRx = {};
};

void computeLayout(TouchRect outRects[CTRL_COUNT], int &outBoxY, int &outBoxH) {
    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 4;
    const int innerW = tftWidth - 2 * innerX;
    const int headerY = STATUS_BAR_HEIGHT + 1;

    // Top-right [X] button inside header bar
    outRects[CTRL_EXIT] = {innerX + innerW - 30, headerY, 30, 16};

    // Row 1: [CYD#1] [AES-GCM] [KEY:ON] [SELF+OTA] — proportional widths fit both 240px and 320px!
    const int gap = 2;
    const int row1Y = headerY + 18;
    const int row1H = 20;
    const int usable1 = innerW - 3 * gap;
    const int w0 = (usable1 * 21) / 100;
    const int w1 = (usable1 * 27) / 100;
    const int w2 = (usable1 * 24) / 100;
    const int w3 = usable1 - (w0 + w1 + w2);
    int cx = innerX;
    outRects[CTRL_NODE] = {cx, row1Y, w0, row1H};
    cx += w0 + gap;
    outRects[CTRL_SUITE] = {cx, row1Y, w1, row1H};
    cx += w1 + gap;
    outRects[CTRL_KEY] = {cx, row1Y, w2, row1H};
    cx += w2 + gap;
    outRects[CTRL_LOOP] = {cx, row1Y, w3, row1H};

    // Row 2: [MSG: ...] [EDIT] [TAMP:0] [SEND >>] — proportional widths fit both 240px and 320px!
    const int row2Y = row1Y + row1H + 3;
    const int row2H = 21;
    const int usable2 = innerW - 3 * gap;
    const int w5 = (usable2 * 16) / 100;
    const int w6 = (usable2 * 22) / 100;
    const int w7 = (usable2 * 24) / 100;
    const int w4 = usable2 - (w5 + w6 + w7);
    cx = innerX;
    outRects[CTRL_MSG] = {cx, row2Y, w4, row2H};
    cx += w4 + gap;
    outRects[CTRL_EDIT] = {cx, row2Y, w5, row2H};
    cx += w5 + gap;
    outRects[CTRL_TAMPER] = {cx, row2Y, w6, row2H};
    cx += w6 + gap;
    outRects[CTRL_SEND] = {cx, row2Y, w7, row2H};

    outBoxY = row2Y + row2H + 4;
    outBoxH = tftHeight - BORDER_OFFSET_FROM_SCREEN_EDGE - 3 - outBoxY;
}

void renderHeaderAndControls(
    const EyeRaTransceiver &trx,
    const ViewState &st,
    const TouchRect rects[CTRL_COUNT]
) {
    const uint16_t pri = bruceConfig.priColor;
    const uint16_t sec = bruceConfig.secColor;
    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 4;
    const int innerW = tftWidth - 2 * innerX;
    const int headerY = STATUS_BAR_HEIGHT + 1;

    // Header bar (tinted dynamically to active CYD UI color)
    const uint16_t hdrBg = trxScale565(pri, 1, 8);
    tft.fillRect(innerX, headerY, innerW - 32, 16, hdrBg);
    tft.setTextSize(FP);
    tft.setTextColor(pri, hdrBg);
    String title = "TX+RX CH" + String(trx.channel()) + " | TX:" + String(trx.txCount()) +
                   " RX:" + String(trx.rxCount());
    tft.drawString(title, innerX + 4, headerY + 4, 1);

    drawPillButton(
        rects[CTRL_EXIT], "X", st.focusedCtrl == CTRL_EXIT, false, kColorRedAlert
    );

    drawPillButton(
        rects[CTRL_NODE],
        trx.nodeId() == kNodeSenderTx ? "CYD #1" : "CYD #2",
        st.focusedCtrl == CTRL_NODE,
        false,
        pri
    );
    drawPillButton(
        rects[CTRL_SUITE],
        shortSuiteLabel(trx.suite()),
        st.focusedCtrl == CTRL_SUITE,
        false,
        isStrongCryptoSuite(trx.suite()) ? kColorGreenOk : kColorAmberLock
    );
    drawPillButton(
        rects[CTRL_KEY],
        trx.rxKeyEnabled() ? "KEY:ON" : "KEY:OFF",
        st.focusedCtrl == CTRL_KEY,
        false,
        trx.rxKeyEnabled() ? pri : kColorAmberLock
    );
    drawPillButton(
        rects[CTRL_LOOP],
        trx.selfLoopbackEnabled() ? "SELF+OTA" : "OTA ONLY",
        st.focusedCtrl == CTRL_LOOP,
        false,
        sec
    );

    drawPillButton(
        rects[CTRL_MSG],
        ">" + st.currentMsg,
        st.focusedCtrl == CTRL_MSG,
        false,
        trxSoft565(pri)
    );
    drawPillButton(
        rects[CTRL_EDIT],
        "EDIT",
        st.focusedCtrl == CTRL_EDIT,
        false,
        sec
    );
    drawPillButton(
        rects[CTRL_TAMPER],
        trx.tamperEnabled() ? "TAMP:1B" : "TAMP:0",
        st.focusedCtrl == CTRL_TAMPER,
        trx.tamperEnabled(),
        trx.tamperEnabled() ? kColorRedAlert : sec
    );
    drawPillButton(
        rects[CTRL_SEND],
        "SEND >>",
        st.focusedCtrl == CTRL_SEND,
        true,
        pri
    );
}

void renderTelemetryBox(const ViewState &st, int boxY, int boxH) {
    const uint16_t pri = bruceConfig.priColor;
    const uint16_t sec = bruceConfig.secColor;
    const uint16_t bg = bruceConfig.bgColor;
    const int innerX = BORDER_OFFSET_FROM_SCREEN_EDGE + 4;
    const int innerW = tftWidth - 2 * innerX;
    const int maxLineChars = (innerW - 10) / LW;

    if (boxH < 40) { return; }

    const uint16_t boxBorder = trxScale565(pri, 3, 10);
    const uint16_t softCol = trxSoft565(pri);
    tft.fillRect(innerX, boxY, innerW, boxH, bg);
    tft.drawRoundRect(innerX, boxY, innerW, boxH, 3, boxBorder);

    tft.setTextSize(FP);

    // 1. TX status row
    String txLine;
    if (!st.hasTx) {
        txLine = "TX > Tap [SEND >>] to transmit EyeRaFrame";
        tft.setTextColor(sec, bg);
    } else {
        txLine = "TX #" + String(st.lastTxSeq) + " [" + String(shortSuiteLabel(st.lastTxSuite)) +
                 "] " + String(st.lastTxWireBytes) + "B" +
                 (st.lastTxTampered ? " (TAMPERED)" : " Sent");
        tft.setTextColor(st.lastTxTampered ? kColorRedAlert : softCol, bg);
    }
    tft.drawString(truncateText(txLine, maxLineChars), innerX + 5, boxY + 4, 1);

    const int divY = boxY + 15;
    tft.drawFastHLine(innerX + 3, divY, innerW - 6, boxBorder);

    // 2. Live RX panel
    if (!st.hasRx) {
        tft.setTextColor(sec, bg);
        tft.drawCentreString("RX < Listening on ESP-NOW (0x5241)...", tftWidth / 2, divY + 16, 1);
        tft.drawCentreString("SELF+OTA receives your own TX + other CYDs", tftWidth / 2, divY + 30, 1);
        return;
    }

    const EyeRaCaptureRecord &rx = st.lastRx;
    String origin = st.lastRxWasSelf ? "SELF-LOOP" : (String(rx.rssi) + "dBm OTA");
    String rxMeta = "RX #" + String(rx.msg_seq) + " <- CYD#" + String(rx.sender_id) + " (" +
                    origin + ") " + String(shortSuiteLabel(rx.suite));
    tft.setTextColor(pri, bg);
    tft.drawString(truncateText(rxMeta, maxLineChars), innerX + 5, divY + 4, 1);

    // Raw ciphertext hex line
    String hexLine = "HEX: " + String(rx.cipher_hex);
    tft.setTextColor(sec, bg);
    tft.drawString(truncateText(hexLine, maxLineChars), innerX + 5, divY + 17, 1);

    // Decrypted plaintext or lockout message
    String txtLine;
    uint16_t txtColor = softCol;
    if (rx.status == FrameDecryptStatus::LOCKED_NO_KEY) {
        txtLine = "MSG: <ENCRYPTED - TOGGLE KEY:ON>";
        txtColor = kColorAmberLock;
    } else if (rx.status == FrameDecryptStatus::TAG_INVALID) {
        txtLine = "MSG: <DROPPED - AUTH/RSA TAG FAILED>";
        txtColor = kColorRedAlert;
    } else if (rx.status == FrameDecryptStatus::MALFORMED) {
        txtLine = "MSG: <MALFORMED FRAME>";
        txtColor = kColorRedAlert;
    } else {
        txtLine = "MSG: \"" + String(rx.decrypted_text) + "\"";
        txtColor = isAuthenticatedDecryptOk(rx.status) ? kColorGreenOk : softCol;
    }
    tft.setTextColor(txtColor, bg);
    tft.drawString(truncateText(txtLine, maxLineChars), innerX + 5, divY + 30, 1);

    // Bottom status badge inside box
    const int badgeY = divY + 44;
    const int badgeH = boxY + boxH - badgeY - 4;
    if (badgeH >= 16) {
        const uint16_t bCol = badgeColorForStatus(rx.status);
        tft.drawRoundRect(innerX + 4, badgeY, innerW - 8, badgeH, 3, bCol);
        tft.setTextColor(bCol, bg);
        tft.drawCentreString(
            decryptStatusToLabel(rx.status),
            tftWidth / 2,
            badgeY + (badgeH - 8) / 2,
            1
        );
    }
}

void redrawFullScreen(
    const EyeRaTransceiver &trx,
    const ViewState &st,
    const TouchRect rects[CTRL_COUNT],
    int boxY,
    int boxH
) {
    drawMainBorder(true);
#if defined(HAS_TOUCH)
    TouchFooter();
#endif
    renderHeaderAndControls(trx, st, rects);
    renderTelemetryBox(st, boxY, boxH);
}

} // namespace

void runCryptoLinkTransceiverView(uint8_t initialNodeId, uint8_t channel) {
    struct TrxSession {
        EyeRaTransceiver trx;
        ViewState st;
        EyeRaCaptureRecord incoming = {};
        TouchRect rects[CTRL_COUNT] = {};
        int boxY = 0;
        int boxH = 0;
    };
    std::unique_ptr<TrxSession> sess(new (std::nothrow) TrxSession());
    if (!sess) {
        displayError("Out of heap for Transceiver", true);
        return;
    }
    EyeRaTransceiver &trx = sess->trx;
    ViewState &st = sess->st;
    TouchRect *rects = sess->rects;

    trx.setNodeId(initialNodeId);
    if (!trx.start(channel)) {
        displayError("ESP-NOW init failed", true);
        return;
    }

#if defined(HAS_TOUCH)
    const bool prevTouchZone = touchZoneOutsideFooterEnabled;
    touchZoneOutsideFooterEnabled = false;
#endif

    computeLayout(rects, sess->boxY, sess->boxH);
    const int boxY = sess->boxY;
    const int boxH = sess->boxH;

    redrawFullScreen(trx, st, rects, boxY, boxH);

    delay(150);
    touchPoint.pressed = false;
    check(AnyKeyPress);

    bool running = true;
    while (running && !returnToMenu) {
        // 1. Poll live incoming RX queue (from other CYDs over ESP-NOW or same-CYD loopback)
        bool wasSelf = false;
        bool gotPacket = false;
        while (trx.pollReceive(sess->incoming, wasSelf)) {
            st.hasRx = true;
            st.lastRx = sess->incoming;
            st.lastRxWasSelf = wasSelf;
            gotPacket = true;
        }
        if (gotPacket) {
            renderHeaderAndControls(trx, st, rects);
            renderTelemetryBox(st, boxY, boxH);
        }

        int triggeredCtrl = -1;

        // 2. Direct touchscreen hit-testing on all 9 controls
        if (touchPoint.pressed) {
            const int tx = touchPoint.x;
            const int ty = touchPoint.y;
            touchPoint.pressed = false;

            if (ty <= tftHeight) {
                for (int i = 0; i < CTRL_COUNT; ++i) {
                    if (rects[i].contains(tx, ty, 2)) {
                        st.focusedCtrl = i;
                        triggeredCtrl = i;
                        break;
                    }
                }
            }
        }

        // 3. Hardware / TouchFooter Prev-Sel-Next navigation fallback
        if (check(NextPress)) {
            st.focusedCtrl = (st.focusedCtrl + 1) % CTRL_COUNT;
            renderHeaderAndControls(trx, st, rects);
        } else if (check(PrevPress)) {
            st.focusedCtrl = (st.focusedCtrl + CTRL_COUNT - 1) % CTRL_COUNT;
            renderHeaderAndControls(trx, st, rects);
        } else if (check(SelPress)) {
            triggeredCtrl = st.focusedCtrl;
        } else if (check(EscPress)) {
            running = false;
        }

        // 4. Execute triggered control action
        if (triggeredCtrl >= 0) {
            switch (triggeredCtrl) {
                case CTRL_NODE:
                    trx.toggleNodeId();
                    renderHeaderAndControls(trx, st, rects);
                    break;

                case CTRL_SUITE:
                    trx.cycleSuite();
                    renderHeaderAndControls(trx, st, rects);
                    break;

                case CTRL_KEY:
                    trx.toggleRxKey();
                    if (st.hasRx) { (void)trx.redecodeLastReceived(st.lastRx); }
                    renderHeaderAndControls(trx, st, rects);
                    renderTelemetryBox(st, boxY, boxH);
                    break;

                case CTRL_LOOP:
                    trx.toggleSelfLoopback();
                    renderHeaderAndControls(trx, st, rects);
                    break;

                case CTRL_MSG:
                    st.presetIdx = (st.presetIdx + 1) % kPresetCount;
                    st.currentMsg = kPresetMessages[st.presetIdx];
                    renderHeaderAndControls(trx, st, rects);
                    break;

                case CTRL_EDIT: {
                    String edited = keyboard(st.currentMsg, 64, "EyeRa Message (<=64 chars):");
#if defined(HAS_TOUCH)
                    touchZoneOutsideFooterEnabled = false;
#endif
                    edited.trim();
                    if (edited.length() > 0) { st.currentMsg = edited; }
                    touchPoint.pressed = false;
                    check(AnyKeyPress);
                    redrawFullScreen(trx, st, rects, boxY, boxH);
                    break;
                }

                case CTRL_TAMPER:
                    trx.toggleTamper();
                    renderHeaderAndControls(trx, st, rects);
                    break;

                case CTRL_SEND: {
                    size_t sentBytes = 0;
                    const bool wasTampered = trx.tamperEnabled();
                    if (trx.sendMessage(st.currentMsg.c_str(), sentBytes)) {
                        st.hasTx = true;
                        st.lastTxSeq = trx.lastTxSeq();
                        st.lastTxSuite = trx.suite();
                        st.lastTxWireBytes = sentBytes;
                        st.lastTxTampered = wasTampered;
                    }
                    renderHeaderAndControls(trx, st, rects);
                    renderTelemetryBox(st, boxY, boxH);
                    break;
                }

                case CTRL_EXIT:
                    running = false;
                    break;

                default:
                    break;
            }
        }

        delay(15);
    }

#if defined(HAS_TOUCH)
    touchZoneOutsideFooterEnabled = prevTouchZone;
#endif
    trx.stop();
}

} // namespace eye_of_ra
