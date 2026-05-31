// Vibecoded with Claude Code — https://claude.ai/code
#include <Arduino.h>
#include <LovyanGFX.hpp>
#include "LGFX_Hosyond_3_5.h"

#define RGB_LED_PIN 48
#define RGB_LED_MAX 25

static LGFX_Hosyond lcd;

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

const int  STATION_COUNT = sizeof(stations) / sizeof(stations[0]);
const char* genres[]     = { "BIG BAND", "JAZZ", "CLASSICAL", "ROCK" };
const int   GENRE_COUNT  = 4;

// ── App state ──────────────────────────────────────────────────────────────
enum Screen { SCREEN_NOWPLAYING, SCREEN_STATIONS };
static Screen      currentScreen  = SCREEN_NOWPLAYING;
static int         currentStation = 0;
static int         currentGenre   = 0;
static const char* songTitle      = "---";
static const char* songArtist     = "---";

// ── Helpers ────────────────────────────────────────────────────────────────
static void setRgbLed(uint8_t r, uint8_t g, uint8_t b) {
    r = (uint16_t)r * RGB_LED_MAX / 255;
    g = (uint16_t)g * RGB_LED_MAX / 255;
    b = (uint16_t)b * RGB_LED_MAX / 255;
    neopixelWrite(RGB_LED_PIN, r, g, b);
}

static void drawGlow(int x, int y, const char* text,
                     const lgfx::IFont* font, float size = 1.0f) {
    lcd.setFont(font);
    lcd.setTextSize(size);
    lcd.setTextDatum(lgfx::MC_DATUM);

    lcd.setTextColor(lcd.color888(0, 52, 65));
    for (int dx = -3; dx <= 3; dx += 3)
        for (int dy = -3; dy <= 3; dy += 3) {
            if (!dx && !dy) continue;
            lcd.drawString(text, x + dx, y + dy);
        }

    lcd.setTextColor(lcd.color888(0, 84, 105));
    for (int dx = -2; dx <= 2; dx += 2)
        for (int dy = -2; dy <= 2; dy += 2) {
            if (!dx && !dy) continue;
            lcd.drawString(text, x + dx, y + dy);
        }

    lcd.setTextColor(lcd.color888(0, 132, 165));
    for (int dx = -1; dx <= 1; dx++)
        for (int dy = -1; dy <= 1; dy++) {
            if (!dx && !dy) continue;
            lcd.drawString(text, x + dx, y + dy);
        }

    lcd.setTextColor(lcd.color888(120, 235, 255));
    lcd.drawString(text, x, y);
}

static void glowLine(int y) {
    lcd.drawFastHLine(20, y - 1, 440, lcd.color888(0, 32, 40));
    lcd.drawFastHLine(20, y,     440, lcd.color888(0, 112, 140));
    lcd.drawFastHLine(20, y + 1, 440, lcd.color888(0, 32, 40));
}

// Returns the genre index for a given station
static int genreIndexOf(int stationIdx) {
    for (int g = 0; g < GENRE_COUNT; g++)
        if (strcmp(stations[stationIdx].genre, genres[g]) == 0) return g;
    return 0;
}

// Step to next (+1) or previous (-1) station within the current genre
static void stepStation(int dir) {
    const char* genre = stations[currentStation].genre;
    int indices[STATION_COUNT], count = 0;
    for (int i = 0; i < STATION_COUNT; i++)
        if (strcmp(stations[i].genre, genre) == 0) indices[count++] = i;
    for (int j = 0; j < count; j++) {
        if (indices[j] == currentStation) {
            int next = j + dir;
            if (next >= 0 && next < count) {
                currentStation = indices[next];
                Serial.printf("Station: %s  %s\n",
                              stations[currentStation].name,
                              stations[currentStation].url);
            }
            return;
        }
    }
}

// ── Now Playing screen ─────────────────────────────────────────────────────
static void drawNowPlaying() {
    lcd.fillScreen(TFT_BLACK);

    const Station& s        = stations[currentStation];
    int            genreIdx = genreIndexOf(currentStation);

    // Current genre label — small, dim, top center
    lcd.setFont(&lgfx::fonts::FreeSans9pt7b);
    lcd.setTextSize(1);
    lcd.setTextDatum(lgfx::MC_DATUM);
    lcd.setTextColor(lcd.color888(0, 80, 100));
    lcd.drawString(s.genre, 240, 22);

    glowLine(44);

    // Station name — large, centered, glowing
    drawGlow(240, 138, s.name, &lgfx::fonts::FreeSansBold18pt7b);

    // Hints + bitrate on one line below station name
    lcd.setFont(&lgfx::fonts::FreeSans9pt7b);
    lcd.setTextSize(1);

    if (genreIdx > 0) {
        char buf[24];
        snprintf(buf, sizeof(buf), "< %s", genres[genreIdx - 1]);
        lcd.setTextDatum(lgfx::ML_DATUM);
        lcd.setTextColor(lcd.color888(0, 140, 175));
        lcd.drawString(buf, 8, 178);
    }

    char bitStr[16];
    snprintf(bitStr, sizeof(bitStr), "%d kbps", s.bitrate);
    lcd.setTextDatum(lgfx::MC_DATUM);
    lcd.setTextColor(lcd.color888(0, 65, 80));
    lcd.drawString(bitStr, 240, 178);

    if (genreIdx < GENRE_COUNT - 1) {
        char buf[24];
        snprintf(buf, sizeof(buf), "%s >", genres[genreIdx + 1]);
        lcd.setTextDatum(lgfx::MR_DATUM);
        lcd.setTextColor(lcd.color888(0, 140, 175));
        lcd.drawString(buf, 472, 178);
    }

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

// Carousel tab: active genre centered + bright, adjacent genres dim on edges
static void drawGenreTabs() {
    lcd.fillRect(0, 0, 480, TAB_H, TFT_BLACK);

    // Active genre — centered, bold, bright
    lcd.setFont(&lgfx::fonts::FreeSansBold12pt7b);
    lcd.setTextSize(1);
    lcd.setTextDatum(lgfx::MC_DATUM);
    lcd.setTextColor(lcd.color888(120, 235, 255));
    lcd.drawString(genres[currentGenre], 240, TAB_H / 2);

    // Glow underline for active
    lcd.drawFastHLine(120, TAB_H - 3, 240, lcd.color888(0, 32, 40));
    lcd.drawFastHLine(120, TAB_H - 2, 240, lcd.color888(0, 112, 140));
    lcd.drawFastHLine(120, TAB_H - 1, 240, lcd.color888(0, 32, 40));

    // Previous genre hint — dim, left edge
    if (currentGenre > 0) {
        char buf[24];
        snprintf(buf, sizeof(buf), "< %s", genres[currentGenre - 1]);
        lcd.setFont(&lgfx::fonts::FreeSans9pt7b);
        lcd.setTextSize(1);
        lcd.setTextDatum(lgfx::ML_DATUM);
        lcd.setTextColor(lcd.color888(0, 65, 80));
        lcd.drawString(buf, 8, TAB_H / 2);
    }

    // Next genre hint — dim, right edge
    if (currentGenre < GENRE_COUNT - 1) {
        char buf[24];
        snprintf(buf, sizeof(buf), "%s >", genres[currentGenre + 1]);
        lcd.setFont(&lgfx::fonts::FreeSans9pt7b);
        lcd.setTextSize(1);
        lcd.setTextDatum(lgfx::MR_DATUM);
        lcd.setTextColor(lcd.color888(0, 65, 80));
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

        int  y        = TAB_H + row * ROW_H;
        bool selected = (i == currentStation);

        if (selected)
            lcd.fillRect(0, y, 480, ROW_H - 1, lcd.color888(0, 12, 16));

        lcd.setFont(&lgfx::fonts::FreeSans12pt7b);
        lcd.setTextSize(1);
        lcd.setTextDatum(lgfx::ML_DATUM);
        lcd.setTextColor(selected ? lcd.color888(120, 235, 255)
                                  : lcd.color888(0, 132, 165));
        lcd.drawString(stations[i].name, 16, y + ROW_H / 2);

        char badge[8];
        snprintf(badge, sizeof(badge), "%d", stations[i].bitrate);
        lcd.setFont(&lgfx::fonts::FreeSans9pt7b);
        lcd.setTextDatum(lgfx::MR_DATUM);
        lcd.setTextColor(selected ? lcd.color888(0, 132, 165)
                                  : lcd.color888(0, 52, 65));
        lcd.drawString(badge, 464, y + ROW_H / 2);

        lcd.drawFastHLine(0, y + ROW_H - 1, 480, lcd.color888(0, 22, 28));
        row++;
    }
}

// ── Touch / swipe handling ─────────────────────────────────────────────────
static bool     touching     = false;
static int      touchStartX  = 0;
static int      touchStartY  = 0;
static int      touchLastX   = 0;
static int      touchLastY   = 0;
static uint32_t touchStartMs = 0;

static void handleTouch() {
    lgfx::touch_point_t tp;
    bool hasTouch = lcd.getTouch(&tp, 1) > 0;

    if (hasTouch) {
        if (!touching) {
            touching     = true;
            touchStartX  = tp.x;
            touchStartY  = tp.y;
            touchStartMs = millis();
        }
        touchLastX = tp.x;
        touchLastY = tp.y;
        return;
    }

    if (!hasTouch && touching) {
        touching = false;
        int  dx      = touchLastX - touchStartX;
        int  dy      = touchLastY - touchStartY;
        int  elapsed = millis() - touchStartMs;

        bool isHSwipe = abs(dx) > 60 && abs(dy) < 50;
        bool isTap    = abs(dx) < 20 && abs(dy) < 20 && elapsed < 500;

        if (currentScreen == SCREEN_NOWPLAYING) {
            if (isTap) {
                currentGenre  = genreIndexOf(currentStation);
                currentScreen = SCREEN_STATIONS;
                drawStationList();
            } else if (isHSwipe) {
                // Swipe left/right changes genre, landing on first station
                int newGenre = genreIndexOf(currentStation) + (dx < 0 ? 1 : -1);
                if (newGenre >= 0 && newGenre < GENRE_COUNT) {
                    currentGenre = newGenre;
                    for (int i = 0; i < STATION_COUNT; i++) {
                        if (strcmp(stations[i].genre, genres[newGenre]) == 0) {
                            currentStation = i;
                            break;
                        }
                    }
                    drawNowPlaying();
                }
            }

        } else {  // SCREEN_STATIONS
            if (isHSwipe) {
                int newGenre = currentGenre + (dx < 0 ? 1 : -1);
                if (newGenre >= 0 && newGenre < GENRE_COUNT) {
                    currentGenre = newGenre;
                    drawStationList();
                }
            } else if (isTap) {
                if (touchStartY < TAB_H) {
                    // Tap on tab area — treat as genre select by position
                    int g = touchStartX / (480 / GENRE_COUNT);
                    if (g >= 0 && g < GENRE_COUNT && g != currentGenre) {
                        currentGenre = g;
                        drawStationList();
                    }
                } else {
                    // Tap on station row
                    int row = (touchStartY - TAB_H) / ROW_H;
                    int cnt = 0;
                    for (int i = 0; i < STATION_COUNT; i++) {
                        if (strcmp(stations[i].genre, genres[currentGenre]) != 0) continue;
                        if (cnt == row) {
                            currentStation = i;
                            currentScreen  = SCREEN_NOWPLAYING;
                            drawNowPlaying();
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

// ── Setup / loop ───────────────────────────────────────────────────────────
void setup() {
    Serial.begin(115200);
    setRgbLed(0, 0, 255);

    lcd.init();
    lcd.setRotation(1);
    lcd.setBrightness(255);

    drawNowPlaying();

    setRgbLed(0, 200, 255);
}

void loop() {
    handleTouch();
}
