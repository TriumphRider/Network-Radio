// Vibecoded with Claude Code — https://claude.ai/code
#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>
#include "LGFX_Hosyond_3_5.h"
#include "secrets.h"
#include <Audio.h>

#define RGB_LED_PIN  48
#define RGB_LED_MAX  25
#define VOL_BTN_PIN   4
#define I2S_BCLK      6
#define I2S_LRC       7
#define I2S_DOUT     14

static LGFX_Hosyond        lcd;
static lgfx::LGFX_Sprite   timeSprite(&lcd);  // redrawn every second
static Audio               audio;

// ── Station data ───────────────────────────────────────────────────────────
struct Station {
    const char* name;
    const char* genre;
    const char* url;
    uint16_t    bitrate;
};

const Station stations[] = {
    { "Radio Art Big Bands",  "BIG BAND",  "http://air-tunein.radioart.com/fBig_bands.mp3",               96 },
    { "Radio 1920",           "BIG BAND",  "http://stream.laut.fm/radio1920",                            128 },
    { "KCEA 89.1FM",          "BIG BAND",  "http://streaming.rubinbroadcasting.com/kcea",                 128 },
    { "1940s Radio",          "BIG BAND",  "http://uk3.internet-radio.com:8082/live",                    128 },
    { "Classic Jazz Radio",   "JAZZ",      "http://jazz-wr01.ice.infomaniak.ch/jazz-wr01-128.mp3",       128 },
    { "Radio Swiss Jazz",     "JAZZ",      "http://stream.srg-ssr.ch/m/rsj/mp3_128",                    128 },
    { "Jazz Radio",           "JAZZ",      "http://jazzradio.ice.infomaniak.ch/jazzradio-high.mp3",      192 },
    { "101 Smooth Jazz",      "JAZZ",      "http://jking.cdnstream1.com/b22139_128mp3",                  128 },
    { "Classic FM UK",        "CLASSICAL", "http://ice-the.musicradio.com/ClassicFMMP3",                 128 },
    { "Your Classical",       "CLASSICAL", "http://relax.stream.publicradio.org/relax.mp3",              128 },
    { "France Musique",       "CLASSICAL", "http://direct.francemusique.fr/live/francemusique-midfi.mp3", 128 },
    { "Virgin Radio 70s",     "ROCK",      "http://icy.unitedradio.it/VirginRock70.mp3",                 128 },
    { "Virgin Classic Rock",  "ROCK",      "http://icy.unitedradio.it/VirginRockClassics.mp3",           128 },
    { "Arrow Classic Rock",   "ROCK",      "http://stream.gal.io/arrow",                                192 },
    { "1.FM Classic Rock",    "ROCK",      "http://strm112.1.fm/crock_mobile_mp3",                      192 },
};

const int   STATION_COUNT = sizeof(stations) / sizeof(stations[0]);
const char* genres[]      = { "BIG BAND", "JAZZ", "CLASSICAL", "ROCK" };
const int   GENRE_COUNT   = 4;

// ── App state ──────────────────────────────────────────────────────────────
enum Screen   { SCREEN_NOWPLAYING, SCREEN_STATIONS };
enum AppState { APP_RUNNING, APP_SCREENSAVER };

static Screen    currentScreen  = SCREEN_NOWPLAYING;
static int       currentStation = 0;
static int       currentGenre   = 0;
static AppState  appState       = APP_RUNNING;

static char songTitle[64]  = "---";
static char songArtist[64] = "---";

static uint32_t lastActivityMs = 0;
static const uint32_t SCREENSAVER_TIMEOUT_MS = 120000;
static const uint32_t WEATHER_INTERVAL_MS    = 1800000;

// ── Weather data ───────────────────────────────────────────────────────────
struct WeatherData { int temp; char description[32]; bool valid; };
static WeatherData weather       = { 0, "NO DATA", false };
static uint32_t    lastWeatherMs = 0;
static int         lastDrawnSec  = -1;
static int         lastDrawnDay  = -1;

// ── Volume state ───────────────────────────────────────────────────────────
static int      currentVolume   = 15;   // 0-21; start at ~70%
static bool     isMuted         = false;
static int      volDirection    = 1;    // +1 = going up, -1 = going down

static bool     btnLast         = false;
static uint32_t btnPressMs      = 0;
static bool     btnLongActive   = false;
static uint32_t volRepeatMs     = 0;
static bool     waitingDblTap   = false;
static uint32_t firstTapMs      = 0;

static bool     showVolOverlay  = false;
static uint32_t volOverlayMs    = 0;
static const uint32_t VOL_LONG_MS    = 500;   // hold before cycling starts
static const uint32_t VOL_REPEAT_MS  = 150;   // step interval while cycling
static const uint32_t VOL_DBTAP_MS   = 350;   // double-tap window
static const uint32_t VOL_OVERLAY_MS = 2000;

// Sprite — full width so large Font7 never clips
static const int SPR_W = 480;
static const int SPR_H = 115;
static const int SPR_X = 0;
static const int SPR_Y = 128 - SPR_H / 2;  // 70

// ── Helpers ────────────────────────────────────────────────────────────────
static void setRgbLed(uint8_t r, uint8_t g, uint8_t b) {
    r = (uint16_t)r * RGB_LED_MAX / 255;
    g = (uint16_t)g * RGB_LED_MAX / 255;
    b = (uint16_t)b * RGB_LED_MAX / 255;
    neopixelWrite(RGB_LED_PIN, r, g, b);
}

// ── drawGlow — works on lcd or a sprite ───────────────────────────────────
static void drawGlow(lgfx::LovyanGFX& dst, int x, int y, const char* text,
                     const lgfx::IFont* font, float size = 1.0f) {
    dst.setFont(font);
    dst.setTextSize(size);
    dst.setTextDatum(lgfx::MC_DATUM);

    dst.setTextColor(dst.color888(0, 52, 65));
    for (int dx = -3; dx <= 3; dx += 3)
        for (int dy = -3; dy <= 3; dy += 3) {
            if (!dx && !dy) continue;
            dst.drawString(text, x + dx, y + dy);
        }
    dst.setTextColor(dst.color888(0, 84, 105));
    for (int dx = -2; dx <= 2; dx += 2)
        for (int dy = -2; dy <= 2; dy += 2) {
            if (!dx && !dy) continue;
            dst.drawString(text, x + dx, y + dy);
        }
    dst.setTextColor(dst.color888(0, 132, 165));
    for (int dx = -1; dx <= 1; dx++)
        for (int dy = -1; dy <= 1; dy++) {
            if (!dx && !dy) continue;
            dst.drawString(text, x + dx, y + dy);
        }
    dst.setTextColor(dst.color888(120, 235, 255));
    dst.drawString(text, x, y);
}

// Convenience wrapper for lcd
static void drawGlow(int x, int y, const char* text,
                     const lgfx::IFont* font, float size = 1.0f) {
    drawGlow(lcd, x, y, text, font, size);
}

static void glowLine(int y) {
    lcd.drawFastHLine(20, y - 1, 440, lcd.color888(0, 32, 40));
    lcd.drawFastHLine(20, y,     440, lcd.color888(0, 112, 140));
    lcd.drawFastHLine(20, y + 1, 440, lcd.color888(0, 32, 40));
}

static int genreIndexOf(int stationIdx) {
    for (int g = 0; g < GENRE_COUNT; g++)
        if (strcmp(stations[stationIdx].genre, genres[g]) == 0) return g;
    return 0;
}

// ── WiFi + NTP ─────────────────────────────────────────────────────────────
static void setupWiFi() {
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.print("WiFi");
    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 10000) {
        delay(250); Serial.print(".");
    }
    if (WiFi.status() != WL_CONNECTED) { Serial.println(" failed"); return; }

    Serial.printf(" %s\n", WiFi.localIP().toString().c_str());
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
    setenv("TZ", "PST8PDT,M3.2.0,M11.1.0", 1);
    tzset();
    struct tm t;
    for (int i = 0; i < 10 && !getLocalTime(&t); i++) delay(500);
}

// ── Weather fetch ──────────────────────────────────────────────────────────
static void fetchWeather() {
    if (WiFi.status() != WL_CONNECTED) return;
    HTTPClient http;
    http.begin("http://api.openweathermap.org/data/2.5/weather"
               "?zip=" OWM_ZIP "&units=" OWM_UNITS "&appid=" OWM_API_KEY);
    if (http.GET() == HTTP_CODE_OK) {
        JsonDocument doc;
        if (!deserializeJson(doc, http.getStream())) {
            weather.temp = (int)roundf((float)doc["main"]["temp"]);
            const char* desc = doc["weather"][0]["description"] | "unknown";
            size_t i = 0;
            for (; desc[i] && i < sizeof(weather.description) - 1; i++)
                weather.description[i] = toupper(desc[i]);
            weather.description[i] = '\0';
            weather.valid = true;
            Serial.printf("Weather: %d F  %s\n", weather.temp, weather.description);
        }
    }
    http.end();
    lastWeatherMs = millis();
}

// ── Now Playing screen ─────────────────────────────────────────────────────
static void drawNowPlaying() {
    lcd.fillScreen(TFT_BLACK);
    const Station& s        = stations[currentStation];
    int            genreIdx = genreIndexOf(currentStation);

    lcd.setFont(&lgfx::fonts::FreeSans9pt7b);
    lcd.setTextSize(1);
    lcd.setTextDatum(lgfx::MC_DATUM);
    lcd.setTextColor(lcd.color888(0, 80, 100));
    lcd.drawString(s.genre, 240, 22);
    glowLine(44);

    if (genreIdx > 0) {
        char buf[24]; snprintf(buf, sizeof(buf), "< %s", genres[genreIdx - 1]);
        lcd.setTextDatum(lgfx::ML_DATUM);
        lcd.setTextColor(lcd.color888(0, 140, 175));
        lcd.drawString(buf, 8, 178);
    }
    char bitStr[16]; snprintf(bitStr, sizeof(bitStr), "%d kbps", s.bitrate);
    lcd.setTextDatum(lgfx::MC_DATUM);
    lcd.setTextColor(lcd.color888(0, 65, 80));
    lcd.drawString(bitStr, 240, 178);
    if (genreIdx < GENRE_COUNT - 1) {
        char buf[24]; snprintf(buf, sizeof(buf), "%s >", genres[genreIdx + 1]);
        lcd.setTextDatum(lgfx::MR_DATUM);
        lcd.setTextColor(lcd.color888(0, 140, 175));
        lcd.drawString(buf, 472, 178);
    }

    drawGlow(240, 138, s.name, &lgfx::fonts::FreeSansBold18pt7b);
    glowLine(205);

    drawGlow(240, 248, songTitle,  &lgfx::fonts::FreeSans12pt7b);
    drawGlow(240, 287, songArtist, &lgfx::fonts::FreeSans9pt7b);

    lcd.setFont(&lgfx::fonts::FreeSans9pt7b);
    lcd.setTextSize(1);
    lcd.setTextDatum(lgfx::MC_DATUM);
    lcd.setTextColor(lcd.color888(0, 40, 50));
    lcd.drawString("TOUCH FOR STATIONS", 240, 313);
}

// ── Station list screen ────────────────────────────────────────────────────
static const int TAB_H = 50;
static const int ROW_H = 54;

static void drawGenreTabs() {
    lcd.fillRect(0, 0, 480, TAB_H, TFT_BLACK);
    lcd.setFont(&lgfx::fonts::FreeSansBold12pt7b);
    lcd.setTextSize(1);
    lcd.setTextDatum(lgfx::MC_DATUM);
    lcd.setTextColor(lcd.color888(120, 235, 255));
    lcd.drawString(genres[currentGenre], 240, TAB_H / 2);
    lcd.drawFastHLine(120, TAB_H - 3, 240, lcd.color888(0, 32, 40));
    lcd.drawFastHLine(120, TAB_H - 2, 240, lcd.color888(0, 112, 140));
    lcd.drawFastHLine(120, TAB_H - 1, 240, lcd.color888(0, 32, 40));
    if (currentGenre > 0) {
        char buf[24]; snprintf(buf, sizeof(buf), "< %s", genres[currentGenre - 1]);
        lcd.setFont(&lgfx::fonts::FreeSans9pt7b); lcd.setTextSize(1);
        lcd.setTextDatum(lgfx::ML_DATUM); lcd.setTextColor(lcd.color888(0, 65, 80));
        lcd.drawString(buf, 8, TAB_H / 2);
    }
    if (currentGenre < GENRE_COUNT - 1) {
        char buf[24]; snprintf(buf, sizeof(buf), "%s >", genres[currentGenre + 1]);
        lcd.setFont(&lgfx::fonts::FreeSans9pt7b); lcd.setTextSize(1);
        lcd.setTextDatum(lgfx::MR_DATUM); lcd.setTextColor(lcd.color888(0, 65, 80));
        lcd.drawString(buf, 472, TAB_H / 2);
    }
    lcd.drawFastHLine(0, TAB_H, 480, lcd.color888(0, 50, 62));
}

static void drawStationList() {
    lcd.fillScreen(TFT_BLACK);
    drawGenreTabs();
    int row = 0;
    for (int i = 0; i < STATION_COUNT; i++) {
        if (strcmp(stations[i].genre, genres[currentGenre]) != 0) continue;
        int  y = TAB_H + row * ROW_H;
        bool selected = (i == currentStation);
        if (selected) lcd.fillRect(0, y, 480, ROW_H - 1, lcd.color888(0, 12, 16));
        lcd.setFont(&lgfx::fonts::FreeSans12pt7b); lcd.setTextSize(1);
        lcd.setTextDatum(lgfx::ML_DATUM);
        lcd.setTextColor(selected ? lcd.color888(120, 235, 255) : lcd.color888(0, 132, 165));
        lcd.drawString(stations[i].name, 16, y + ROW_H / 2);
        char badge[8]; snprintf(badge, sizeof(badge), "%d", stations[i].bitrate);
        lcd.setFont(&lgfx::fonts::FreeSans9pt7b); lcd.setTextDatum(lgfx::MR_DATUM);
        lcd.setTextColor(selected ? lcd.color888(0, 132, 165) : lcd.color888(0, 52, 65));
        lcd.drawString(badge, 464, y + ROW_H / 2);
        lcd.drawFastHLine(0, y + ROW_H - 1, 480, lcd.color888(0, 22, 28));
        row++;
    }
}

// ── Screensaver ────────────────────────────────────────────────────────────
static const char* dayNames[]   = {
    "SUNDAY","MONDAY","TUESDAY","WEDNESDAY","THURSDAY","FRIDAY","SATURDAY"
};
static const char* monthNames[] = {
    "JAN","FEB","MAR","APR","MAY","JUN","JUL","AUG","SEP","OCT","NOV","DEC"
};

// Redraws everything except the time area (which is handled by the sprite)
static void drawScreensaverStatic(const struct tm& t) {
    lcd.fillScreen(TFT_BLACK);

    drawGlow(240, 28, dayNames[t.tm_wday], &lgfx::fonts::FreeSansBold12pt7b);

    glowLine(50);
    // Time area left blank — sprite will cover SPR_X..SPR_X+SPR_W, SPR_Y..SPR_Y+SPR_H

    char dateStr[24];
    snprintf(dateStr, sizeof(dateStr), "%s  %d,  %d",
             monthNames[t.tm_mon], t.tm_mday, t.tm_year + 1900);
    drawGlow(240, 210, dateStr, &lgfx::fonts::FreeSans12pt7b);

    glowLine(232);

    char weatherStr[48];
    if (weather.valid)
        snprintf(weatherStr, sizeof(weatherStr), "%d F   %s", weather.temp, weather.description);
    else
        strcpy(weatherStr, "WEATHER UNAVAILABLE");
    drawGlow(240, 258, weatherStr, &lgfx::fonts::FreeSans9pt7b);

    lcd.setTextColor(lcd.color888(0, 55, 68));
    lcd.drawString(stations[currentStation].name, 240, 292);
}

// Redraws only the time sprite — no full-screen clear
static void drawTimeSprite(const struct tm& t) {
    timeSprite.fillSprite(TFT_BLACK);
    char timeStr[12];
    snprintf(timeStr, sizeof(timeStr), "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
    drawGlow(timeSprite, SPR_W / 2 - 18, SPR_H / 2, timeStr, &lgfx::fonts::Font7, 2.0f);
    timeSprite.pushSprite(SPR_X, SPR_Y);
}

static void enterScreensaver() {
    appState = APP_SCREENSAVER;
    struct tm t;
    if (!getLocalTime(&t)) return;
    drawScreensaverStatic(t);
    drawTimeSprite(t);
    lastDrawnSec = t.tm_sec;
    lastDrawnDay = t.tm_yday;
}

// ── Volume overlay ─────────────────────────────────────────────────────────
static void drawVolumeOverlay() {
    const int bx = 20, by = 293, bw = 440, bh = 20;
    lcd.fillRect(0, 285, 480, 35, TFT_BLACK);

    lcd.setFont(&lgfx::fonts::FreeSans9pt7b);
    lcd.setTextSize(1);
    lcd.setTextDatum(lgfx::MC_DATUM);
    lcd.setTextColor(lcd.color888(120, 235, 255));

    if (isMuted) {
        lcd.drawString("MUTED", 240, by + bh / 2);
        return;
    }

    // Bar outline
    lcd.drawRect(bx, by, bw, bh, lcd.color888(0, 84, 105));
    // Fill proportional to volume
    int fill = (bw - 2) * currentVolume / 21;
    if (fill > 0)
        lcd.fillRect(bx + 1, by + 1, fill, bh - 2, lcd.color888(0, 132, 165));
    // Bright leading edge
    if (fill > 2)
        lcd.drawFastVLine(bx + fill, by + 1, bh - 2, lcd.color888(120, 235, 255));

    char buf[12];
    snprintf(buf, sizeof(buf), "VOL  %d%%", currentVolume * 100 / 21);
    lcd.drawString(buf, 240, by + bh / 2);
}

static void clearVolumeOverlay() {
    lcd.fillRect(0, 285, 480, 35, TFT_BLACK);
    lcd.setFont(&lgfx::fonts::FreeSans9pt7b);
    lcd.setTextSize(1);
    lcd.setTextDatum(lgfx::MC_DATUM);
    if (appState == APP_SCREENSAVER) {
        lcd.setTextColor(lcd.color888(0, 55, 68));
        lcd.drawString(stations[currentStation].name, 240, 292);
    } else if (currentScreen == SCREEN_NOWPLAYING) {
        lcd.setTextColor(lcd.color888(0, 40, 50));
        lcd.drawString("TOUCH FOR STATIONS", 240, 313);
    }
}

static void changeVolume(int delta) {
    currentVolume = constrain(currentVolume + delta, 0, 21);
    audio.setVolume(currentVolume);
    Serial.printf("Vol: %d\n", currentVolume);
    showVolOverlay = true;
    volOverlayMs   = millis();
    drawVolumeOverlay();
}

static void toggleMute() {
    if (isMuted) {
        isMuted = false;
        audio.setVolume(currentVolume);
    } else {
        isMuted = true;
        audio.setVolume(0);
    }
    showVolOverlay = true;
    volOverlayMs   = millis();
    drawVolumeOverlay();
}

static void handleVolume() {
    uint32_t now = millis();
    bool high    = digitalRead(VOL_BTN_PIN);

    // Rising edge
    if (high && !btnLast) {
        btnPressMs    = now;
        btnLongActive = false;
        volDirection  = -volDirection;  // reverse each new press
    }

    // Sustained hold — start cycling after threshold
    if (high && btnLast && !btnLongActive) {
        if (now - btnPressMs > VOL_LONG_MS) {
            btnLongActive = true;
            volRepeatMs   = now;
            if (isMuted) { isMuted = false; audio.setVolume(currentVolume); }
        }
    }

    // Cycling — bounce direction at limits
    if (high && btnLongActive && (now - volRepeatMs > VOL_REPEAT_MS)) {
        if (currentVolume >= 21 && volDirection > 0) volDirection = -1;
        if (currentVolume <= 0  && volDirection < 0) volDirection = +1;
        changeVolume(volDirection);
        volRepeatMs = now;
    }

    // Falling edge
    if (!high && btnLast) {
        if (!btnLongActive) {
            if (waitingDblTap && (now - firstTapMs < VOL_DBTAP_MS)) {
                waitingDblTap = false;
                toggleMute();
            } else {
                waitingDblTap = true;
                firstTapMs    = now;
            }
        }
        btnLongActive = false;
    }

    // Double-tap window expired without second tap
    if (waitingDblTap && (now - firstTapMs > VOL_DBTAP_MS))
        waitingDblTap = false;

    btnLast = high;
}

// ── Touch / swipe handling ─────────────────────────────────────────────────
static bool     touching     = false;
static int      touchStartX  = 0, touchStartY  = 0;
static int      touchLastX   = 0, touchLastY   = 0;
static uint32_t touchStartMs = 0;

static void handleTouch() {
    lgfx::touch_point_t tp;
    bool hasTouch = lcd.getTouch(&tp, 1) > 0;

    if (hasTouch) {
        if (!touching) {
            touching = true;
            touchStartX = tp.x; touchStartY = tp.y;
            touchStartMs = millis();
            lastActivityMs = millis();

            if (appState == APP_SCREENSAVER) {
                appState = APP_RUNNING;
                if (currentScreen == SCREEN_NOWPLAYING) drawNowPlaying();
                else drawStationList();
                return;
            }
        }
        touchLastX = tp.x; touchLastY = tp.y;
        return;
    }

    if (!hasTouch && touching) {
        touching = false;
        int dx = touchLastX - touchStartX, dy = touchLastY - touchStartY;
        int elapsed = millis() - touchStartMs;
        bool isHSwipe = abs(dx) > 60 && abs(dy) < 50;
        bool isTap    = abs(dx) < 20 && abs(dy) < 20 && elapsed < 500;

        if (currentScreen == SCREEN_NOWPLAYING) {
            if (isTap) {
                currentGenre  = genreIndexOf(currentStation);
                currentScreen = SCREEN_STATIONS;
                drawStationList();
            } else if (isHSwipe) {
                int newGenre = genreIndexOf(currentStation) + (dx < 0 ? 1 : -1);
                if (newGenre >= 0 && newGenre < GENRE_COUNT) {
                    currentGenre = newGenre;
                    for (int i = 0; i < STATION_COUNT; i++)
                        if (strcmp(stations[i].genre, genres[newGenre]) == 0)
                            { currentStation = i; break; }
                    strncpy(songTitle,  "---", sizeof(songTitle));
                    strncpy(songArtist, "---", sizeof(songArtist));
                    drawNowPlaying();
                    audio.connecttohost(stations[currentStation].url);
                }
            }
        } else {
            if (isHSwipe) {
                int newGenre = currentGenre + (dx < 0 ? 1 : -1);
                if (newGenre >= 0 && newGenre < GENRE_COUNT)
                    { currentGenre = newGenre; drawStationList(); }
            } else if (isTap) {
                if (touchStartY < TAB_H) {
                    int g = touchStartX / (480 / GENRE_COUNT);
                    if (g >= 0 && g < GENRE_COUNT && g != currentGenre)
                        { currentGenre = g; drawStationList(); }
                } else {
                    int row = (touchStartY - TAB_H) / ROW_H, cnt = 0;
                    for (int i = 0; i < STATION_COUNT; i++) {
                        if (strcmp(stations[i].genre, genres[currentGenre]) != 0) continue;
                        if (cnt == row) {
                            currentStation = i; currentScreen = SCREEN_NOWPLAYING;
                            strncpy(songTitle,  "---", sizeof(songTitle));
                            strncpy(songArtist, "---", sizeof(songArtist));
                            drawNowPlaying();
                            audio.connecttohost(stations[i].url);
                            Serial.printf("Station: %s\n  %s\n",
                                          stations[i].name, stations[i].url);
                            break;
                        }
                        cnt++;
                    }
                }
            }
        }
    }
}

// ── ICY metadata callbacks (called by audio.loop()) ───────────────────────
void audio_info(const char* info) {
    Serial.printf("[audio] %s\n", info);
}

void audio_showstation(const char* info) {
    Serial.printf("[station] %s\n", info);
}

void audio_showstreamtitle(const char* info) {
    Serial.printf("[title] %s\n", info);
    char buf[128];
    strncpy(buf, info, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    char* sep = strstr(buf, " - ");
    if (sep) {
        *sep = '\0';
        strncpy(songArtist, buf,     sizeof(songArtist) - 1);
        strncpy(songTitle,  sep + 3, sizeof(songTitle)  - 1);
    } else {
        strncpy(songTitle,  buf, sizeof(songTitle)  - 1);
        strncpy(songArtist, "",  sizeof(songArtist) - 1);
    }
    songTitle[sizeof(songTitle)   - 1] = '\0';
    songArtist[sizeof(songArtist) - 1] = '\0';
    if (currentScreen == SCREEN_NOWPLAYING && appState == APP_RUNNING)
        drawNowPlaying();
}

// ── Setup / loop ───────────────────────────────────────────────────────────
void setup() {
    Serial.begin(115200);
    setRgbLed(0, 0, 255);

    lcd.init();
    lcd.setRotation(1);
    lcd.setBrightness(255);

    pinMode(VOL_BTN_PIN, INPUT);
    timeSprite.createSprite(SPR_W, SPR_H);

    drawNowPlaying();
    lastActivityMs = millis();

    setupWiFi();
    if (WiFi.status() == WL_CONNECTED) fetchWeather();

    audio.setPinout(I2S_BCLK, I2S_LRC, I2S_DOUT);
    audio.setVolume(currentVolume);
    if (WiFi.status() == WL_CONNECTED)
        audio.connecttohost(stations[currentStation].url);

    setRgbLed(0, 200, 255);
}

void loop() {
    audio.loop();
    handleTouch();
    handleVolume();

    // Clear volume overlay after timeout
    if (showVolOverlay && !isMuted && millis() - volOverlayMs > VOL_OVERLAY_MS) {
        showVolOverlay = false;
        clearVolumeOverlay();
    }

    if (appState == APP_RUNNING &&
        millis() - lastActivityMs > SCREENSAVER_TIMEOUT_MS) {
        enterScreensaver();
        return;
    }

    if (appState == APP_SCREENSAVER) {
        struct tm t;
        if (getLocalTime(&t) && t.tm_sec != lastDrawnSec) {
            drawTimeSprite(t);
            lastDrawnSec = t.tm_sec;
            // Redraw static layer at midnight
            if (t.tm_yday != lastDrawnDay) {
                drawScreensaverStatic(t);
                lastDrawnDay = t.tm_yday;
            }
        }
    }

    if (millis() - lastWeatherMs > WEATHER_INTERVAL_MS) {
        fetchWeather();
        if (appState == APP_SCREENSAVER) {
            struct tm t;
            if (getLocalTime(&t)) {
                drawScreensaverStatic(t);
                drawTimeSprite(t);
            }
        }
    }
}
