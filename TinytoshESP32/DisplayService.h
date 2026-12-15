#ifndef DISPLAY_SERVICE_H
#define DISPLAY_SERVICE_H

#include <Adafruit_SSD1306.h>
#include <U8g2_for_Adafruit_GFX.h>
#include <Wire.h>

#include "structs.h"
#include "PixelMac.h"

class DisplayService {
public:
    Adafruit_SSD1306 display;

    DisplayService(int width, int height, int reset_pin);
    void begin(int sda, int scl);
    void setDisplayLanguage(const String& lang);
    
    void showOLEDStatus(std::initializer_list<String> lines, bool clear = true);
    void drawTimeScreen(const Config& config, String timeStr, String dateStr);
    void drawCalendarScreen(const Config& config, const CalendarData& calendar);
    void drawWeatherScreen(const Config& config, const WeatherData& data, const String& currentTime);
    void drawAQIScreen(const Config& config, const AirQualityData& data, const String& currentTime);
    void drawDaylightScreen(const Config& config, const DaylightData& data);
    void drawMoonScreen(const Config& config, const MoonData& data);
    void drawIssScreen(const Config& config, const IssData& data);
    void drawPopulationScreen(const Config& config, const PopulationData& data);
    void drawCryptoScreen(const Config& config, const CryptoData& data);
    void drawCurrencyScreen(const Config& config, const CurrencyData& data, int multiplier);
    void drawStockScreen(const Config& config, const StockData& data);
    void drawPcScreen(const PcStats& pcStats);
    void drawMediaScreen(const PcMedia& media);
    void drawBambuScreen(const BambuData& bambu);
    void drawFlightScreen(const Config& config, const FlightData& data);
    void drawInfoScreen(const unsigned char* image = nullptr, String text = "No Data");

    void drawScreen(int screenIndex, const AppState& state, int subIndex = 0);
    bool transitioning() const { return transition.active(); }
    void tickTransition();
    void cancelTransition();

    bool isScreenEnabled(const AppState& state, int screenIndex);
    bool showingPixelMac() const { return currentScreen == SCREEN_PIXEL_MAC; }
    void seedPixelMac(uint32_t s) { pixelMac.seed(s); }
    PixelMac::CycleStep schedulePixelMac(uint32_t now, const PixelMac::Signals& signals,
                                        bool blocked, bool allowPopups) {
        return pixelMac.schedule(now, signals, showingPixelMac(), blocked, allowPopups);
    }
    void onManualPixelMacOpen(uint32_t now) { pixelMac.triggerManualWink(now); }
    void cancelPixelMacOverlay() { pixelMac.cancelOverlay(); }
    bool isPixelMacOverlayActive() const { return pixelMac.isOverlayActive(); }
    bool updatePixelMac(uint32_t now, bool visible) {
        return pixelMac.tick(now, visible);
    }
    void drawCurrentScreen(const AppState& state, bool night = false);
    void switchToNextScreen(const AppState& state);
    void switchToPreviousScreen(const AppState& state);
    void jumpToFirstEnabledScreen(const AppState& state);
    bool isOnFirstEnabledScreen(const AppState& state);

    void setContrast(bool dim);
    bool flushDisplay(bool force = false);
    void invalidateFrameCache();

private:
    U8G2_FOR_ADAFRUIT_GFX u8g2;
    bool russianDisplay = false;
    uint8_t screenBufferOld[1024];
    uint8_t screenBufferNew[1024];

    static bool hasNonAscii(const String& text);
    static void popUtf8Char(String& text);
    int measureUtf8Width(const String& text, bool small = false);
    void drawUtf8TopLeft(int x, int yTop, const String& text, bool small = false, uint16_t color = SSD1306_WHITE);
    void drawUtf8Baseline(int x, int yBaseline, const String& text, bool small = false, uint16_t color = SSD1306_WHITE);
    String trimUtf8ToWidth(String text, int maxW, bool small, bool& trimmed, int dotsW = 8);

    PixelMac::Companion pixelMac;
    int currentScreen = 0;
    int currentSubScreen = 0;
    int lastContrast = -1;
    bool lastFrameValid = false;

    static const int CONTRAST_DIM = 1;
    static const int CONTRAST_MAX = 255;

    int getFirstEnabledScreen(const AppState& state);

    int getNextAnimationEffect(uint16_t mask);
    void beginTransition(int nextScreen, int nextSub, const AppState& state);
    DisplayTransition transition;

    const unsigned char* getWeatherBitmap(int wmo_code, bool is_day);
    const unsigned char* getAQIBitmap(int val, bool is_eu);
};

#endif