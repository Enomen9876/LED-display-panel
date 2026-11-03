#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <pgmspace.h>

// ---------------- WIFI / SERVER CONFIG ----------------

// Wi-Fi sit vytvorena primo ESP32.
// Heslo musi mit alespon 8 znaku.
const char* AP_SSID     = "vtipkovacka";
const char* AP_PASSWORD = "jokejoke";

// Prihlaseni do weboveho rozhrani.
const bool USE_WEB_AUTH = true;
const char* WEB_USER = "admin";
const char* WEB_PASS = "admin123";

// ---------------- PIN CONFIG & CONSTANTS ----------------

#define PIN_SERIAL_IN 12
#define PIN_CLOCK     13
#define PIN_STROBE    14
#define PIN_OE        15

// Bezpečné piny pro 7 řádků (kompletně mimo Flash/PSRAM paměť)
int pnpPins[7] = {16, 17, 18, 33, 34, 35, 36};
#define ROWS 7
#define BYTES_PER_ROW 28
#define COLS (BYTES_PER_ROW * 8)

#define MESSAGE_COUNT 10
#define MAX_MESSAGE_LENGTH 180

uint8_t screen[ROWS][BYTES_PER_ROW];

// Hardwarove flagy.
bool useLatch = true;
bool invertOE = false;
bool invertPNP = false;
bool lsbFirst = true;
bool invertData = false;

// ---------------- WEB SERVER ----------------

WebServer server(80);

// ---------------- DISPLAY STATE ----------------

enum DisplayMode {
    MODE_MESSAGE,
    MODE_COUNTDOWN
};

DisplayMode displayMode = MODE_MESSAGE;

String messages[MESSAGE_COUNT] = {
    "AHOJ SE MAS?",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    ""
};

String activeMessage = "AHOJ SE MAS?";
int currentMessageIndex = 0;

uint16_t periodSec = 60;
uint32_t periodMs = 60000UL;

uint16_t scrollDelayMs = 100;

// scrollPos = 0 znamena, ze prvni znak je hned na levem okraji displeje.
// Tim zmizi dlouha prodleva mezi koncem odpoctu a zacatkem zpravy.
int scrollPos = 0;
unsigned long lastScrollMove = 0;

unsigned long countdownEndMs = 0;
long lastShownSecond = -1;

// ---------------- FONT 5x7 ----------------

//     ...
// };
//
// Musí zůstat před funkcí drawChar().
const uint8_t font5x7[][5] PROGMEM = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, // Space (32)
    {0x00, 0x00, 0x5F, 0x00, 0x00}, // !
    {0x00, 0x07, 0x00, 0x07, 0x00}, // "
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, // #
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, // $
    {0x23, 0x13, 0x08, 0x64, 0x62}, // %
    {0x36, 0x49, 0x55, 0x22, 0x50}, // &
    {0x00, 0x05, 0x03, 0x00, 0x00}, // '
    {0x00, 0x1C, 0x22, 0x41, 0x00}, // (
    {0x00, 0x41, 0x22, 0x1C, 0x00}, // )
    {0x14, 0x08, 0x3E, 0x08, 0x14}, // *
    {0x08, 0x08, 0x3E, 0x08, 0x08}, // +
    {0x00, 0x50, 0x30, 0x00, 0x00}, // ,
    {0x08, 0x08, 0x08, 0x08, 0x08}, // -
    {0x00, 0x60, 0x60, 0x00, 0x00}, // .
    {0x20, 0x10, 0x08, 0x04, 0x02}, // /
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // 0
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // 1
    {0x42, 0x61, 0x51, 0x49, 0x46}, // 2
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // 3
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // 4
    {0x27, 0x45, 0x45, 0x45, 0x39}, // 5
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // 6
    {0x01, 0x71, 0x09, 0x05, 0x03}, // 7
    {0x36, 0x49, 0x49, 0x49, 0x36}, // 8
    {0x06, 0x49, 0x49, 0x29, 0x1E}, // 9
    {0x00, 0x36, 0x36, 0x00, 0x00}, // :
    {0x00, 0x56, 0x36, 0x00, 0x00}, // ;
    {0x08, 0x14, 0x22, 0x41, 0x00}, // <
    {0x14, 0x14, 0x14, 0x14, 0x14}, // =
    {0x00, 0x41, 0x22, 0x14, 0x08}, // >
    {0x02, 0x01, 0x51, 0x09, 0x06}, // ?
    {0x32, 0x49, 0x79, 0x41, 0x3E}, // @
    {0x7C, 0x12, 0x11, 0x12, 0x7C}, // A
    {0x7F, 0x49, 0x49, 0x49, 0x36}, // B
    {0x3E, 0x41, 0x41, 0x41, 0x22}, // C
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, // D
    {0x7F, 0x49, 0x49, 0x49, 0x41}, // E
    {0x7F, 0x09, 0x09, 0x09, 0x01}, // F
    {0x3E, 0x41, 0x49, 0x49, 0x7A}, // G
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, // H
    {0x00, 0x41, 0x7F, 0x41, 0x00}, // I
    {0x20, 0x40, 0x41, 0x3F, 0x01}, // J
    {0x7F, 0x08, 0x14, 0x22, 0x41}, // K
    {0x7F, 0x40, 0x40, 0x40, 0x40}, // L
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, // M
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, // N
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, // O
    {0x7F, 0x09, 0x09, 0x09, 0x06}, // P
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, // Q
    {0x7F, 0x09, 0x19, 0x29, 0x46}, // R
    {0x46, 0x49, 0x49, 0x49, 0x31}, // S
    {0x01, 0x01, 0x7F, 0x01, 0x01}, // T
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, // U
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, // V
    {0x3F, 0x40, 0x38, 0x40, 0x3F}, // W
    {0x63, 0x14, 0x08, 0x14, 0x63}, // X
    {0x07, 0x08, 0x70, 0x08, 0x07}, // Y
    {0x61, 0x51, 0x49, 0x45, 0x43}, // Z
    {0x00, 0x7F, 0x41, 0x41, 0x00}, // [
    {0x02, 0x04, 0x08, 0x10, 0x20}, // \
    {0x00, 0x41, 0x41, 0x7F, 0x00}, // ]
    {0x04, 0x02, 0x01, 0x02, 0x04}, // ^
    {0x40, 0x40, 0x40, 0x40, 0x40}, // _
    {0x00, 0x01, 0x02, 0x04, 0x00}, // `
    {0x20, 0x54, 0x54, 0x54, 0x78}, // a
    {0x7F, 0x48, 0x44, 0x44, 0x38}, // b
    {0x38, 0x44, 0x44, 0x44, 0x20}, // c
    {0x38, 0x44, 0x44, 0x48, 0x7F}, // d
    {0x38, 0x54, 0x54, 0x54, 0x18}, // e
    {0x08, 0x7E, 0x09, 0x01, 0x02}, // f
    {0x0C, 0x52, 0x52, 0x52, 0x3E}, // g
    {0x7F, 0x08, 0x04, 0x04, 0x78}, // h
    {0x00, 0x44, 0x7D, 0x40, 0x00}, // i
    {0x20, 0x40, 0x44, 0x3D, 0x00}, // j
    {0x7F, 0x10, 0x28, 0x44, 0x00}, // k
    {0x00, 0x41, 0x7F, 0x40, 0x00}, // l
    {0x7C, 0x04, 0x18, 0x04, 0x78}, // m
    {0x7C, 0x08, 0x04, 0x04, 0x78}, // n
    {0x38, 0x44, 0x44, 0x44, 0x38}, // o
    {0x7C, 0x14, 0x14, 0x14, 0x08}, // p
    {0x08, 0x14, 0x14, 0x18, 0x7C}, // q
    {0x7C, 0x08, 0x04, 0x04, 0x08}, // r
    {0x48, 0x54, 0x54, 0x54, 0x20}, // s
    {0x04, 0x3F, 0x44, 0x40, 0x20}, // t
    {0x3C, 0x40, 0x40, 0x20, 0x7C}, // u
    {0x1C, 0x20, 0x40, 0x20, 0x1C}, // v
    {0x3C, 0x40, 0x30, 0x40, 0x3C}, // w
    {0x44, 0x28, 0x10, 0x28, 0x44}, // x
    {0x0C, 0x50, 0x50, 0x50, 0x3C}, // y
    {0x44, 0x64, 0x54, 0x4C, 0x44}  // z
};

// ---------------- TEXT NORMALIZATION ----------------

String normalizeText(String s) {
    // Displejovy font je jen ASCII 5x7. Diakritiku prevadime na ASCII
    // a mala pismena mapujeme na velka, protoze male znaky byly na panelu spatne citelne/mapovane.
    s.replace("á", "A"); s.replace("Á", "A");
    s.replace("č", "C"); s.replace("Č", "C");
    s.replace("ď", "D"); s.replace("Ď", "D");
    s.replace("é", "E"); s.replace("É", "E");
    s.replace("ě", "E"); s.replace("Ě", "E");
    s.replace("í", "I"); s.replace("Í", "I");
    s.replace("ň", "N"); s.replace("Ň", "N");
    s.replace("ó", "O"); s.replace("Ó", "O");
    s.replace("ř", "R"); s.replace("Ř", "R");
    s.replace("š", "S"); s.replace("Š", "S");
    s.replace("ť", "T"); s.replace("Ť", "T");
    s.replace("ú", "U"); s.replace("Ú", "U");
    s.replace("ů", "U"); s.replace("Ů", "U");
    s.replace("ý", "Y"); s.replace("Ý", "Y");
    s.replace("ž", "Z"); s.replace("Ž", "Z");

    for (int i = 0; i < s.length(); i++) {
        uint8_t c = (uint8_t)s[i];

        if (c >= 'a' && c <= 'z') {
            s.setCharAt(i, (char)(c - 'a' + 'A'));
            continue;
        }

        if (c < 32 || c > 126) {
            s.setCharAt(i, ' ');
        }
    }

    s.trim();
    return s;
}

String htmlEscape(String s) {
    s.replace("&", "&amp;");
    s.replace("<", "&lt;");
    s.replace(">", "&gt;");
    s.replace("\"", "&quot;");
    s.replace("'", "&#39;");
    return s;
}

// ---------------- MESSAGE HELPERS ----------------

int getActiveMessageCount() {
    int count = 0;

    for (int i = 0; i < MESSAGE_COUNT; i++) {
        if (messages[i].length() > 0) {
            count++;
        }
    }

    return count;
}

int findFirstNonEmptyMessage() {
    for (int i = 0; i < MESSAGE_COUNT; i++) {
        if (messages[i].length() > 0) {
            return i;
        }
    }

    return -1;
}

int findNextNonEmptyMessage(int fromIndex) {
    for (int step = 1; step <= MESSAGE_COUNT; step++) {
        int idx = (fromIndex + step) % MESSAGE_COUNT;

        if (messages[idx].length() > 0) {
            return idx;
        }
    }

    return -1;
}

void selectMessageByIndex(int idx) {
    if (idx >= 0 && idx < MESSAGE_COUNT && messages[idx].length() > 0) {
        currentMessageIndex = idx;
        activeMessage = messages[idx];
    } else {
        currentMessageIndex = 0;
        activeMessage = " ";
    }
}

void selectFirstMessage() {
    selectMessageByIndex(findFirstNonEmptyMessage());
}

void selectNextMessage() {
    int nextIndex = findNextNonEmptyMessage(currentMessageIndex);
    selectMessageByIndex(nextIndex);
}

// ---------------- CORE RENDERING ----------------

void setPixel(int x, int y, bool on) {
    if (x < 0 || x >= COLS || y < 0 || y >= ROWS) return;

    int byteIdx = x / 8;
    int bitIdx = x % 8;

    if (on) {
        screen[y][byteIdx] |= (0x80 >> bitIdx);
    } else {
        screen[y][byteIdx] &= ~(0x80 >> bitIdx);
    }
}

void clearBuffer() {
    memset(screen, 0, sizeof(screen));
}

void drawChar(int x, char c) {
    // Pojistka: kdyby se do kresleni dostalo male pismeno, vykresli se jako velke.
    if (c >= 'a' && c <= 'z') {
        c = c - 'a' + 'A';
    }

    if (c < 32 || c > 122) c = 32;

    int idx = c - 32;

    for (int col = 0; col < 5; col++) {
        uint8_t line = pgm_read_byte(&font5x7[idx][col]);

        for (int row = 0; row < 7; row++) {
            setPixel(x + col, row, (line >> row) & 0x01);
        }
    }
}

void drawText(int x, const String& text) {
    for (int i = 0; i < text.length(); i++) {
        drawChar(x, text[i]);
        x += 6;

        if (x > COLS) break;
    }
}

int getTextWidth(const String& text) {
    return text.length() * 6;
}

// ---------------- HARDWARE CONTROL ----------------

void sendRowData(int row) {
    digitalWrite(PIN_OE, invertOE ? HIGH : LOW);

    if (useLatch) {
        digitalWrite(PIN_STROBE, LOW);
    }

    for (int i = BYTES_PER_ROW - 1; i >= 0; i--) {
        uint8_t data = screen[row][i];

        if (invertData) {
            data = ~data;
        }

        shiftOut(PIN_SERIAL_IN, PIN_CLOCK, lsbFirst ? LSBFIRST : MSBFIRST, data);
    }

    if (useLatch) {
        digitalWrite(PIN_STROBE, HIGH);
    }

    digitalWrite(PIN_OE, invertOE ? LOW : HIGH);
}

void disableAllRows() {
    for (int i = 0; i < ROWS; i++) {
        digitalWrite(pnpPins[i], invertPNP ? HIGH : LOW);
    }
}

void enableRow(int r) {
    digitalWrite(pnpPins[r], invertPNP ? LOW : HIGH);
}

void refreshPanelOnce() {
    for (int row = 0; row < ROWS; row++) {
        disableAllRows();
        sendRowData(row);
        enableRow(row);
        delayMicroseconds(1000);
    }
}

// ---------------- DISPLAY LOGIC ----------------

void startMessageCycle() {
    displayMode = MODE_MESSAGE;

    // x = -scrollPos, tedy tato hodnota znamena start na prave hrane panelu.
    // Proti puvodnimu -COLS zde neni dlouha prazdna prodleva, protoze
    // prvni znak je viditelny hned.
    scrollPos = -(COLS - 6);

    lastScrollMove = 0;
    clearBuffer();
}

void startCountdown() {
    displayMode = MODE_COUNTDOWN;
    countdownEndMs = millis() + periodMs;
    lastShownSecond = -1;
    clearBuffer();
}

void updateScrollingMessage() {
    unsigned long now = millis();

    if (now - lastScrollMove < scrollDelayMs) {
        return;
    }

    lastScrollMove = now;

    clearBuffer();

    int x = -scrollPos;
    drawText(x, activeMessage);

    scrollPos++;

    int messageWidth = getTextWidth(activeMessage);

    // Jakmile cela zprava odjede doleva, zacne odpocet.
    if (scrollPos > messageWidth) {
        startCountdown();
    }
}

void updateCountdownDisplay() {
    unsigned long now = millis();

    if ((int32_t)(now - countdownEndMs) >= 0) {
        selectNextMessage();
        startMessageCycle();
        return;
    }

    long secondsLeft = (countdownEndMs - now + 999) / 1000;

    if (secondsLeft == lastShownSecond) {
        return;
    }

    lastShownSecond = secondsLeft;

    clearBuffer();

    String text = String(secondsLeft) + "s";
    int x = (COLS - getTextWidth(text)) / 2;

    if (x < 0) x = 0;

    drawText(x, text);
}

void updateDisplayContent() {
    if (displayMode == MODE_MESSAGE) {
        updateScrollingMessage();
    } else {
        updateCountdownDisplay();
    }
}

// ---------------- WEB AUTH ----------------

bool checkAuth() {
    if (!USE_WEB_AUTH) {
        return true;
    }

    if (server.authenticate(WEB_USER, WEB_PASS)) {
        return true;
    }

    server.requestAuthentication(BASIC_AUTH, "ESP32 Display", "Zadejte jmeno a heslo");
    return false;
}

// ---------------- WEB PAGES ----------------

String makePage() {
    String modeText = displayMode == MODE_MESSAGE ? "zprava bezi" : "odpocet";

    String page;
    page.reserve(9000);

    page += "<!DOCTYPE html>";
    page += "<html lang='cs'>";
    page += "<head>";
    page += "<meta charset='utf-8'>";
    page += "<meta name='viewport' content='width=device-width, initial-scale=1'>";
    page += "<title>ESP32 Display</title>";
    page += "<style>";
    page += "body{font-family:Arial,sans-serif;background:#111;color:#eee;margin:0;padding:24px;}";
    page += ".box{max-width:760px;margin:auto;background:#1e1e1e;padding:22px;border-radius:14px;box-shadow:0 0 20px #000;}";
    page += "h1{margin-top:0;font-size:24px;}";
    page += "label{display:block;margin-top:12px;font-weight:bold;}";
    page += "input,button{width:100%;box-sizing:border-box;font-size:18px;padding:12px;margin-top:6px;border-radius:8px;border:0;}";
    page += "input{background:#2b2b2b;color:#fff;}";
    page += "button{background:#36a852;color:#fff;font-weight:bold;cursor:pointer;margin-top:20px;}";
    page += ".info{background:#2b2b2b;padding:12px;border-radius:8px;margin:12px 0;}";
    page += ".small{font-size:14px;color:#aaa;line-height:1.4;}";
    page += ".row{display:grid;grid-template-columns:90px 1fr;gap:10px;align-items:end;}";
    page += "@media(max-width:600px){.row{display:block;}}";
    page += "</style>";
    page += "</head>";
    page += "<body>";
    page += "<div class='box'>";
    page += "<h1>ESP32 Display</h1>";

    page += "<div class='info'>";
    page += "<b>Aktualni zprava:</b><br>";
    page += htmlEscape(activeMessage);
    page += "<br><br>";
    page += "<b>Aktualni radek:</b> ";
    page += String(currentMessageIndex + 1);
    page += " / ";
    page += String(MESSAGE_COUNT);
    page += "<br>";
    page += "<b>Aktivnich zprav:</b> ";
    page += String(getActiveMessageCount());
    page += "<br>";
    page += "<b>Perioda odpoctu:</b> ";
    page += String(periodSec);
    page += " s<br>";
    page += "<b>Stav:</b> ";
    page += modeText;
    page += "</div>";

    page += "<form method='POST' action='/save'>";

    page += "<h2>Texty k cyklickemu vysilani</h2>";
    page += "<p class='small'>Vyplnene radky se vysilaji dokola. Prazdne radky se preskakuji.</p>";

    for (int i = 0; i < MESSAGE_COUNT; i++) {
        page += "<div class='row'>";
        page += "<label for='message";
        page += String(i);
        page += "'>Zprava ";
        page += String(i + 1);
        page += "</label>";
        page += "<input id='message";
        page += String(i);
        page += "' name='message";
        page += String(i);
        page += "' maxlength='";
        page += String(MAX_MESSAGE_LENGTH);
        page += "' value='";
        page += htmlEscape(messages[i]);
        page += "'>";
        page += "</div>";
    }

    page += "<label>Perioda mezi zpravami [s]</label>";
    page += "<input name='period' type='number' min='5' max='3600' value='";
    page += String(periodSec);
    page += "'>";

    page += "<label>Rychlost scrollovani [ms na krok]</label>";
    page += "<input name='speed' type='number' min='20' max='1000' value='";
    page += String(scrollDelayMs);
    page += "'>";

    page += "<button type='submit'>Ulozit a spustit cyklus</button>";
    page += "</form>";

    page += "<p class='small'>";
    page += "Mala pismena se automaticky prevedou na velka. Ceske znaky se prevedou bez diakritiky. ";
    page += "Vychozi adresa ESP32 v AP rezimu je <b>192.168.4.1</b>.";
    page += "</p>";

    page += "</div>";
    page += "</body>";
    page += "</html>";

    return page;
}

void handleRoot() {
    if (!checkAuth()) return;

    server.send(200, "text/html; charset=utf-8", makePage());
}

void handleSave() {
    if (!checkAuth()) return;

    for (int i = 0; i < MESSAGE_COUNT; i++) {
        String argName = "message" + String(i);
        String msg = server.arg(argName);
        msg.trim();

        if (msg.length() > MAX_MESSAGE_LENGTH) {
            msg = msg.substring(0, MAX_MESSAGE_LENGTH);
        }

        messages[i] = normalizeText(msg);
    }

    int newPeriod = server.arg("period").toInt();
    if (newPeriod < 5) newPeriod = 5;
    if (newPeriod > 3600) newPeriod = 3600;

    periodSec = newPeriod;
    periodMs = (uint32_t)periodSec * 1000UL;

    int newSpeed = server.arg("speed").toInt();
    if (newSpeed < 20) newSpeed = 20;
    if (newSpeed > 1000) newSpeed = 1000;

    scrollDelayMs = newSpeed;

    selectFirstMessage();
    startMessageCycle();

    server.sendHeader("Location", "/");
    server.send(303);
}

void handleNotFound() {
    if (!checkAuth()) return;

    server.send(404, "text/plain; charset=utf-8", "Stranka nenalezena.");
}

// ---------------- SETUP & LOOP ----------------

void setup() {
    Serial.begin(115200);

    pinMode(PIN_SERIAL_IN, OUTPUT);
    pinMode(PIN_CLOCK, OUTPUT);
    pinMode(PIN_STROBE, OUTPUT);
    pinMode(PIN_OE, OUTPUT);

    for (int i = 0; i < ROWS; i++) {
        pinMode(pnpPins[i], OUTPUT);
    }

    disableAllRows();
    clearBuffer();

    for (int i = 0; i < MESSAGE_COUNT; i++) {
        messages[i] = normalizeText(messages[i]);
    }

    selectFirstMessage();

    WiFi.mode(WIFI_AP);

    bool apStarted = WiFi.softAP(AP_SSID, AP_PASSWORD);

    Serial.println();
    Serial.println("System Ready.");

    if (apStarted) {
        Serial.print("WiFi AP: ");
        Serial.println(AP_SSID);

        Serial.print("WiFi password: ");
        Serial.println(AP_PASSWORD);

        Serial.print("Open browser: http://");
        Serial.println(WiFi.softAPIP());
    } else {
        Serial.println("ERROR: WiFi AP se nepodarilo spustit.");
    }

    server.on("/", HTTP_GET, handleRoot);
    server.on("/save", HTTP_POST, handleSave);
    server.onNotFound(handleNotFound);
    server.begin();

    Serial.println("HTTP server started.");

    startMessageCycle();
}

void loop() {
    server.handleClient();

    updateDisplayContent();

    refreshPanelOnce();
}