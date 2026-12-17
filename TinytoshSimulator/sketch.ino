
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Fonts/Picopixel.h>
#include <OneButton.h>
#include <U8g2_for_Adafruit_GFX.h>
#include <Wire.h>
#include <time.h>

#include "DisplayI18n.h"
#include "PixelMac.h"
#include "images.h"
#include "structs.h"

Adafruit_SSD1306 display(128, 64, &Wire, -1);
U8G2_FOR_ADAFRUIT_GFX u8g2;
OneButton button;

AppState appState;
PixelMac::Companion pixelMac;
bool demoSignals = false;
uint32_t demoStart = 0;

int currentScreen = 0;
int currentSubScreen = 0;
unsigned long lastScreenSwitch = 0;

uint8_t screenBufferOld[1024];
uint8_t screenBufferNew[1024];

const int CONTRAST_DIM = 1;
const int CONTRAST_MAX = 255;

String getCurrentTimeShort(String format) {
    time_t now = time(nullptr);
    struct tm timeinfo;
    localtime_r(&now, &timeinfo);
    char time_str[12];
    if (format == "12") strftime(time_str, sizeof(time_str), "%I:%M", &timeinfo);
    else strftime(time_str, sizeof(time_str), "%H:%M", &timeinfo);
    return String(time_str);
}

String getFullDate(const String& lang = "en") {
    bool ru = DisplayI18n::isRussian(lang.c_str());
    struct tm timeinfo;
    if (!getLocalTime(&timeinfo)) return DisplayI18n::text(DisplayI18n::TextKey::NoDate, ru);
    return String(DisplayI18n::formatFullDate(timeinfo, ru).c_str());
}

String formatMinsFromMidnight(int mins, String format, bool show_ampm = true) {
    if (mins == -1) return "--:--";
    int h = mins / 60;
    int m = mins % 60;
    char buf[12];
    if (format == "24") {
        snprintf(buf, sizeof(buf), "%02d:%02d", h, m);
    } else {
        int displayH = h % 12;
        if (displayH == 0) displayH = 12;
        if (show_ampm) {
            const char* ampm = (h >= 12) ? "PM" : "AM";
            snprintf(buf, sizeof(buf), "%02d:%02d %s", displayH, m, ampm);
        } else {
            snprintf(buf, sizeof(buf), "%02d:%02d", displayH, m);
        }
    }
    return String(buf);
}

String formatDurationMins(int mins) {
    if (mins == -1) return "--";
    char buf[12];
    snprintf(buf, sizeof(buf), "%dh %dm", mins / 60, mins % 60);
    return String(buf);
}

String getWeatherDescription(int wmo_code) {
    if (wmo_code == 0) return "Clear Sky";
    if (wmo_code >= 1 && wmo_code <= 3) return "Cloudy";
    if (wmo_code >= 45 && wmo_code <= 48) return "Fog";
    if (wmo_code >= 51 && wmo_code <= 67) return "Rain";
    if (wmo_code >= 71 && wmo_code <= 77) return "Snow";
    if (wmo_code >= 95) return "Thunder";
    return "Unknown";
}

long long getLivePopulation(long long basePop, double growth, int year) {
    if (basePop <= 0 || year <= 0) return basePop;

    struct tm timeinfo = {0};
    timeinfo.tm_year = year - 1900;
    timeinfo.tm_mon = 0;
    timeinfo.tm_mday = 1;

    time_t baseline = mktime(&timeinfo);
    time_t now = time(nullptr);

    if (now < baseline) return basePop;

    double growth_per_sec = (basePop * (growth / 100.0)) / 31557600.0;
    double diff_sec = difftime(now, baseline);

    return basePop + (long long)(diff_sec * growth_per_sec);
}

const float ISS_ORBIT_INCLINATION_DEG = 51.64f;
const float ISS_ORBIT_PERIOD_MIN = 92.68f;
const float EARTH_ROTATION_DEG_PER_MIN = 360.0f / 1436.07f;
const long ISS_MAX_DIRECTION_SAMPLE_GAP_SEC = 900;
const float ISS_PASS_STEP_MIN = 0.5f;
const float ISS_MAX_PASS_MIN = 120.0f;

bool isIssValid(const IssData& data) { return !isnan(data.latitude); }

bool issPredictPosition(const IssData& data, float minutesAhead, float& lat, float& lon) {
  lat = data.latitude;
  lon = data.longitude;

  long sampleGap = data.timestamp - data.prev_timestamp;
  if (isnan(data.prev_latitude) || sampleGap <= 0 || sampleGap > ISS_MAX_DIRECTION_SAMPLE_GAP_SEC) return false;

  // Circular-orbit approximation: latitude follows sin(lat) = sin(i) * sin(u), u = angle travelled from the ascending node
  bool ascending = data.latitude >= data.prev_latitude;
  float inc = radians(ISS_ORBIT_INCLINATION_DEG);
  float s = constrain(sinf(radians(data.latitude)) / sinf(inc), -1.0f, 1.0f);
  float u0 = ascending ? asinf(s) : (PI - asinf(s));
  float u = u0 + TWO_PI * minutesAhead / ISS_ORBIT_PERIOD_MIN;

  // Longitude along the orbit (relative to the node), unwrapped so it keeps pace with u
  float lambda0 = atan2f(cosf(inc) * sinf(u0), cosf(u0));
  float lambdaDiff = atan2f(cosf(inc) * sinf(u), cosf(u)) - lambda0;
  lambdaDiff += TWO_PI * roundf(((u - u0) - lambdaDiff) / TWO_PI);

  lat = degrees(asinf(sinf(inc) * sinf(u)));
  lon = data.longitude + degrees(lambdaDiff) - EARTH_ROTATION_DEG_PER_MIN * minutesAhead;
  lon = fmodf(lon + 180.0f, 360.0f);
  if (lon < 0) lon += 360.0f;
  lon -= 180.0f;
  return true;
}

bool getIssPassWindow(const IssData& data, float nowMin, float& startMin, float& endMin) {
  float lat, lon, prevLon;
  if (!issPredictPosition(data, nowMin, lat, prevLon)) return false;

  // Walk back, then forward, until the ground track wraps around the map edge
  startMin = nowMin;
  for (float t = nowMin - ISS_PASS_STEP_MIN; t > nowMin - ISS_MAX_PASS_MIN; t -= ISS_PASS_STEP_MIN) {
    issPredictPosition(data, t, lat, lon);
    if (fabsf(lon - prevLon) > 180.0f) break;
    startMin = t;
    prevLon = lon;
  }

  issPredictPosition(data, nowMin, lat, prevLon);
  endMin = nowMin;
  for (float t = nowMin + ISS_PASS_STEP_MIN; t < nowMin + ISS_MAX_PASS_MIN; t += ISS_PASS_STEP_MIN) {
    issPredictPosition(data, t, lat, lon);
    if (fabsf(lon - prevLon) > 180.0f) break;
    endMin = t;
    prevLon = lon;
  }
  return true;
}

// Mock sample is static, so the "current" position is just the sample itself
void getIssCurrentPosition(const IssData& data, float& lat, float& lon) {
    lat = data.latitude;
    lon = data.longitude;
}

float issDistanceFrom(const IssData& data, float lat, float lon) {
  float issLat, issLon;
  getIssCurrentPosition(data, issLat, issLon);

  float dLat = radians(issLat - lat);
  float dLon = radians(issLon - lon);
  float a = sinf(dLat / 2) * sinf(dLat / 2) + cosf(radians(lat)) * cosf(radians(issLat)) * sinf(dLon / 2) * sinf(dLon / 2);
  float earthRadius = (data.units == "miles") ? 3958.8f : 6371.0f;
  return earthRadius * 2 * atan2f(sqrtf(a), sqrtf(1 - a));
}

String getIssOceanName(float lat, float lon) {
  // Rough bounding boxes only, good enough for an "over the ..." label
  if (lat > 66) return "Arctic Ocean";
  if (lat < -60) return "Southern Ocean";
  if (lat > 30 && lat < 46 && lon > -6 && lon < 36) return "Mediterranean Sea";
  if (lat > 40.5 && lat < 47 && lon > 27.5 && lon < 42) return "Black Sea";
  if (lat > 36 && lat < 47.5 && lon > 46.5 && lon < 55) return "Caspian Sea";
  if (lat > 12 && lat < 30 && lon > 32 && lon < 44) return "Red Sea";
  if (lat < 30 && lon > 20 && (lon < 100 || (lat < -10 && lon < 147))) return "Indian Ocean";
  bool atlantic = (lon > -70 && lon < 20) || (lat > 8 && lon > -98 && lon <= -70 && !(lat < 18 && lon < -83));
  return atlantic ? "Atlantic Ocean" : "Pacific Ocean";
}

String getIssLocationName(const IssData& data) {
  if (data.country_code.length() == 2 && data.country_code != "??") {
    for (const auto& country : allCountries) {
      if (data.country_code.equalsIgnoreCase(country.code)) return country.name;
    }
    return data.country_code;
  }
  if (data.country_code == "??") return getIssOceanName(data.latitude, data.longitude);
  return "";
}

const unsigned char* getWeatherBitmap(int wmo_code, bool is_day) {
    if (wmo_code == 0) {
        return is_day ? icon_sun : icon_moon;
    } else if (wmo_code >= 1 && wmo_code <= 3) {
        return is_day ? icon_cloud : icon_cloud_moon;
    } else if (wmo_code >= 45 && wmo_code <= 48) return icon_fog;
    else if (wmo_code >= 51 && wmo_code <= 67) return icon_rain;
    else if (wmo_code >= 71 && wmo_code <= 77) return icon_snow;
    else if (wmo_code >= 95) return icon_thunder;
    return icon_cloud;
}

const unsigned char* getAQIBitmap(int val, bool is_eu) {
    if (is_eu) {
        if (val <= 20) return icon_smile;
        if (val <= 60) return icon_neutral;
        if (val <= 80) return icon_bad;
        return icon_dead;
    } else {
        if (val <= 50)  return icon_smile;
        if (val <= 100) return icon_neutral;
        if (val <= 150) return icon_bad;
        return icon_dead;
    }
}

bool russianDisplay = false;
void drawInfoScreen(const unsigned char* image = nullptr, String text = "No Data");

void setDisplayLanguage(const String& lang) {
    russianDisplay = DisplayI18n::isRussian(lang.c_str());
}

bool hasNonAscii(const String& text) {
    for (size_t i = 0; i < text.length(); i++) {
        if ((uint8_t)text[i] >= 0x80) return true;
    }
    return false;
}

void popUtf8Char(String& text) {
    if (text.length() == 0) return;
    int idx = text.length() - 1;
    while (idx > 0 && ((uint8_t)text[idx] & 0xC0) == 0x80) {
        idx--;
    }
    text = text.substring(0, idx);
}

int measureUtf8Width(const String& text, bool small) {
    if (hasNonAscii(text)) {
        u8g2.setFont(small ? u8g2_font_4x6_t_cyrillic : u8g2_font_5x8_t_cyrillic);
        return u8g2.getUTF8Width(text.c_str());
    }
    int16_t x1, y1;
    uint16_t w, h;
    display.setTextSize(1);
    display.setFont(small ? &Picopixel : nullptr);
    display.getTextBounds(text.c_str(), 0, 0, &x1, &y1, &w, &h);
    return (int)w;
}

void drawUtf8TopLeft(int x, int yTop, const String& text, bool small, uint16_t color = SSD1306_WHITE) {
    if (hasNonAscii(text)) {
        u8g2.setFont(small ? u8g2_font_4x6_t_cyrillic : u8g2_font_5x8_t_cyrillic);
        u8g2.setForegroundColor(color);
        int baselineOffset = small ? 5 : 7;
        u8g2.setCursor(x, yTop + baselineOffset);
        u8g2.print(text);
        return;
    }
    display.setTextColor(color);
    display.setTextSize(1);
    if (small) {
        display.setFont(&Picopixel);
        display.setCursor(x, yTop + 5);
    } else {
        display.setFont();
        display.setCursor(x, yTop);
    }
    display.print(text);
}

void drawUtf8Baseline(int x, int yBaseline, const String& text, bool small, uint16_t color = SSD1306_WHITE) {
    if (hasNonAscii(text)) {
        u8g2.setFont(small ? u8g2_font_4x6_t_cyrillic : u8g2_font_5x8_t_cyrillic);
        u8g2.setForegroundColor(color);
        u8g2.setCursor(x, yBaseline);
        u8g2.print(text);
        return;
    }
    display.setTextColor(color);
    display.setTextSize(1);
    if (small) {
        display.setFont(&Picopixel);
        display.setCursor(x, yBaseline);
    } else {
        display.setFont();
        display.setCursor(x, yBaseline - 7);
    }
    display.print(text);
}

String trimUtf8ToWidth(String text, int maxW, bool small, bool& trimmed, int dotsW = 9) {
    trimmed = false;
    if (measureUtf8Width(text, small) <= maxW) return text;
    while (text.length() > 0) {
        popUtf8Char(text);
        text.trim();
        if (measureUtf8Width(text, small) + dotsW <= maxW) {
            trimmed = true;
            break;
        }
    }
    return text;
}

void showOLEDStatus(std::initializer_list<String> lines, bool clear) {
    if (clear) display.clearDisplay();

    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setTextSize(1);
    display.setFont(); 
    
    int lineHeight = 10;
    int cursorY = 0;
    int16_t x1, y1;
    uint16_t w, h;
    
    for (const String& line : lines) {
        if (line == "\n") { 
            cursorY += lineHeight / 2;
            continue;
        }

        int w = measureUtf8Width(line, false);
        int xStart = (display.width() - w) / 2;
        drawUtf8TopLeft(xStart, cursorY, line, false);
        
        cursorY += lineHeight;
        
        if (cursorY >= display.height()) break;
    }
    
    display.display();
}

void drawTimeScreen(const Config& config, String timeStr, String dateStr) {
    display.clearDisplay();

    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setTextSize(1);
    display.setFont(); 

    int16_t x1, y1;
    uint16_t w, h;

    if (config.date_display) {
        display.setTextSize(3);
        display.getTextBounds(timeStr, 0, 0, &x1, &y1, &w, &h);
        display.setCursor((128 - w) / 2, 10);
        display.print(timeStr);

        int dateW = measureUtf8Width(dateStr, false);
        drawUtf8TopLeft((128 - dateW) / 2, 48, dateStr, false);
    } else {
        display.setTextSize(4);
        display.getTextBounds(timeStr, 0, 0, &x1, &y1, &w, &h);

        int xPos = (128 - w) / 2;
        int yPos = (64 - h) / 2 - y1;

        display.setCursor(xPos, yPos);
        display.print(timeStr);
    }
}

void drawCalendarScreen(const Config& config, const CalendarData& calendar) {
    display.clearDisplay();

    time_t now = time(nullptr);
    struct tm timeinfo;
    localtime_r(&now, &timeinfo);

    int day = timeinfo.tm_mday;
    int mon = timeinfo.tm_mon; 
    int year = timeinfo.tm_year + 1900;
    int wday = timeinfo.tm_wday; 

    bool ru = DisplayI18n::isRussian(config.display_lang.c_str());

    // 1. Check if Today is a Holiday
    String todayHolidayName = "";
    if (config.calendar_show_holidays) {
        char todayBuf[16];
        snprintf(todayBuf, sizeof(todayBuf), "%04d-%02d-%02d", year, mon + 1, day);
        String todayStr = String(todayBuf);
        for (int i = 0; i < calendar.count; i++) {
            if (calendar.items[i].date == todayStr) {
                if (ru && calendar.items[i].local_name.length() > 0) {
                    todayHolidayName = calendar.items[i].local_name;
                } else {
                    todayHolidayName = calendar.items[i].name;
                }
                break;
            }
        }
    }

    // 2. Draw Main Text
    int colWidth = config.calendar_minimal ? 128 : 57;

    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setFont(); 

    int16_t x1, y1; uint16_t w, h;

    display.setTextSize(3);
    display.getTextBounds(String(day).c_str(), 0, 0, &x1, &y1, &w, &h);
    display.setCursor((colWidth - w) / 2, 3);
    display.print(day);

    const char* monthLabel = DisplayI18n::monthUpper(mon, ru);
    int monthW = measureUtf8Width(monthLabel, false);
    drawUtf8TopLeft((colWidth - monthW) / 2, 29, monthLabel, false);

    display.setFont();
    display.setTextSize(1);
    display.getTextBounds(String(year).c_str(), 0, 0, &x1, &y1, &w, &h);
    display.setCursor((colWidth - w) / 2, 53);
    display.print(year);

    if (todayHolidayName != "") {
        String lines[2] = {"", ""};
        int l = 0, start = 0;
        if (!hasNonAscii(todayHolidayName)) todayHolidayName.toUpperCase();
        
        while (start < (int)todayHolidayName.length() && l < 2) {
            int spaceIdx = todayHolidayName.indexOf(' ', start);
            if (spaceIdx == -1) spaceIdx = todayHolidayName.length();
            String word = todayHolidayName.substring(start, spaceIdx);
            
            String testLine = lines[l].length() == 0 ? word : lines[l] + " " + word;
            int testW = measureUtf8Width(testLine, true);
            
            if (testW > colWidth) {
                if (lines[l].length() == 0) { lines[l] = word; l++; }
                else { l++; if (l < 2) lines[l] = word; }
            } else {
                lines[l] = testLine;
            }
            start = spaceIdx + 1;
        }

        int numLines = (lines[1].length() > 0) ? 2 : 1;
        int cursorY = (numLines == 1) ? 47 : 44; 

        for (int i = 0; i < numLines; i++) {
            if (lines[i].length() > 0) {
                int lineW = measureUtf8Width(lines[i], true);
                bool truncated = false;
                while (lineW > colWidth && lines[i].length() > 0) {
                    popUtf8Char(lines[i]);
                    lineW = measureUtf8Width(lines[i] + ".", true);
                    truncated = true;
                }
                if (truncated) lines[i] += ".";
                lineW = measureUtf8Width(lines[i], true);

                drawUtf8Baseline((colWidth - lineW) / 2, cursorY, lines[i], true);
                cursorY += 6; 
            }
        }
        display.setFont(); 
    } else {
        const char* weekdayLabel = DisplayI18n::weekdayFull(wday, ru);
        int wdW = measureUtf8Width(weekdayLabel, false);
        drawUtf8TopLeft((colWidth - wdW) / 2, 41, weekdayLabel, false);
    }

    // 3. Stop if in Minimalistic Mode
    if (config.calendar_minimal) return;

    // 4. Right Column Grid Setup
    int daysInMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0)) daysInMonth[1] = 29; 
    int numDays = daysInMonth[mon];

    int firstWday = (wday - ((day - 1) % 7) + 7) % 7; 
    
    bool isMondayFirst = (config.calendar_start_day == "mon");
    int startCol = isMondayFirst ? ((firstWday + 6) % 7) : firstWday;

    int totalCells = startCol + numDays;
    int numLines = (totalCells + 6) / 7;

    display.setFont(&Picopixel);
    
    int colCenters[] = {62, 72, 82, 92, 102, 112, 122}; 
    
    for (int i = 0; i < 7; i++) {
        const char* hdr = DisplayI18n::calendarHeader(i, isMondayFirst, ru);
        int hdrW = measureUtf8Width(hdr, true);
        drawUtf8Baseline(colCenters[i] - (hdrW / 2), 6, hdr, true);
    }
    display.setFont(&Picopixel);
    
    int lineY = (numLines == 6) ? 8 : 9; 
    display.drawLine(59, lineY, 126, lineY, SSD1306_WHITE); 

    int rowY = (numLines == 6) ? 16 : 18; 
    int rowSpacing = (numLines == 6) ? 9 : 10;

    int currCol = startCol;

    for (int d = 1; d <= numDays; d++) {
        char dateBuf[16];
        snprintf(dateBuf, sizeof(dateBuf), "%04d-%02d-%02d", year, mon + 1, d);
        String dateStr = String(dateBuf);
        
        bool isHoliday = false;
        if (config.calendar_show_holidays) {
            for (int i = 0; i < calendar.count; i++) {
                if (calendar.items[i].date == dateStr) {
                    isHoliday = true;
                    break;
                }
            }
        }

        int xCenter = colCenters[currCol];

        if (isHoliday) {
            display.fillRect(xCenter - 4, rowY - 5, 9, 7, SSD1306_WHITE);
            display.setTextColor(SSD1306_BLACK); 
        } else {
            display.setTextColor(SSD1306_WHITE);
        }

        String dStr = String(d);
        display.getTextBounds(dStr.c_str(), 0, 0, &x1, &y1, &w, &h);
        display.setCursor(xCenter - (w / 2), rowY);
        display.print(dStr);

        display.setTextColor(SSD1306_WHITE); 

        if (d == day) {
            display.drawRect(xCenter - 5, rowY - 6, 11, 9, SSD1306_WHITE);
        }

        currCol++;
        if (currCol > 6) {
            currCol = 0;
            rowY += rowSpacing;
        }
    }
}

void drawWeatherScreen(const Config& config, const WeatherData& data, const String& currentTime) {
    display.clearDisplay();

    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setTextSize(1);
    display.setFont();

    int16_t x1, y1;
    uint16_t w, h;

    bool valid = !isnan(data.temp) && data.weather_code != -1;

    bool showHeader = config.weather_show_header;

    String weatherKeys[6];
    int weatherKeyCount = 0;
    for (int i = 0; i < 6; i++) {
        if (config.weather_values[i].length() > 0) weatherKeys[weatherKeyCount++] = config.weather_values[i];
    }

    auto weatherIconFor = [&](const String& key) -> const unsigned char* {
        if (key == "feels") return icon_feel;
        if (key == "humidity") return icon_drop;
        if (key == "wind") return icon_wind;
        if (key == "precipitation") return icon_precipitation;
        if (key == "pressure") return icon_pressure;
        if (key == "visibility") return icon_visibility;
        return icon_drop;
    };

    bool ru = DisplayI18n::isRussian(config.display_lang.c_str());

    auto weatherTextFor = [&](const String& key) -> String {
        if (!valid) return "--";
        if (key == "feels") return config.round_temps ? String((int)round(data.apparent_temperature)) : String(data.apparent_temperature, 1);
        if (key == "humidity") return String(data.humidity) + "%";
        if (key == "wind") return String((int)round(data.wind_speed)) + DisplayI18n::text(DisplayI18n::TextKey::UnitKm, ru);
        if (key == "precipitation") return isnan(data.precipitation_probability) ? "--" : String((int)round(data.precipitation_probability)) + "%";
        if (key == "pressure") return isnan(data.pressure) ? "--" : String((int)round(data.pressure)) + DisplayI18n::text(DisplayI18n::TextKey::UnitHpa, ru);
        if (key == "visibility") return isnan(data.visibility) ? "--" : String(data.visibility / 1000.0, 1) + DisplayI18n::text(DisplayI18n::TextKey::UnitKm, ru);
        return "--";
    };

    auto drawWeatherRow = [&](int count, int y) {
        for (int i = 0; i < count; i++) {
            const String& key = weatherKeys[i];
            int xIcon = 5 + i * 43;
            display.drawBitmap(xIcon, y, weatherIconFor(key), 8, 8, SSD1306_WHITE);
            String val = weatherTextFor(key);
            int xVal = xIcon + 10;
            drawUtf8TopLeft(xVal, y + 1, val, false);
            if (key == "feels") {
                int valW = measureUtf8Width(val, false);
                display.drawBitmap(xVal + valW, y + 1, degree_icon_small, 4, 4, SSD1306_WHITE);
            }
        }
    };

    auto drawWeatherList = [&]() {
        int margin = 3;
        int rowH = 8;
        int xIcon = display.width() - margin - rowH;
        float gap = (float)(display.height() - 2 * margin - weatherKeyCount * rowH) / (weatherKeyCount + 1);
        for (int i = 0; i < weatherKeyCount; i++) {
            int y = (int)round(margin + gap * (i + 1) + rowH * i);
            const String& key = weatherKeys[i];
            String val = weatherTextFor(key);
            int valW = measureUtf8Width(val, false);
            bool hasDegree = (key == "feels");
            int contentW = valW + (hasDegree ? 4 : 0);
            int xText = xIcon - 5 - contentW;
            drawUtf8TopLeft(xText, y + 1, val, false);
            if (hasDegree) {
                display.drawBitmap(xText + valW, y + 1, degree_icon_small, 4, 4, SSD1306_WHITE);
            }
            display.drawBitmap(xIcon, y, weatherIconFor(key), 8, 8, SSD1306_WHITE);
        }
    };

    if (showHeader) {
        // 1. Header (City and Time)
        display.setTextSize(1);
        String cityStr = valid ? config.city : DisplayI18n::text(DisplayI18n::TextKey::NoLocation, ru);

        int yHeader = 2;

        display.getTextBounds(currentTime.c_str(), 0, 0, &x1, &y1, &w, &h);
        int xTime = display.width() - w - 2;

        int cityMaxWidth = xTime - 2 - 3;
        bool cityTrimmed = false;
        cityStr = trimUtf8ToWidth(cityStr, cityMaxWidth, false, cityTrimmed, 8);
        int cityW = measureUtf8Width(cityStr, false);
        drawUtf8TopLeft(2, yHeader, cityStr, false);
        if (cityTrimmed) {
            display.drawBitmap(2 + cityW, yHeader, icon_dots, 8, 8, SSD1306_WHITE);
        }

        display.setFont();
        display.setTextSize(1);
        display.setCursor(xTime, yHeader);
        display.print(currentTime);

        int ySeparator = 14;
        display.drawFastHLine(0, ySeparator, display.width(), SSD1306_WHITE);

        // 2. Weather Icon and Description
        int yMiddleStart = 18;
        int middleHeight = 35;

        int iconSize = 24;
        int rightMargin = 5;
        int xRightEdge = display.width() - rightMargin;

        int xIcon = xRightEdge - iconSize;
        int yIcon = yMiddleStart + 1;

        const unsigned char* iconBitmap = valid ? getWeatherBitmap(data.weather_code, data.is_day) : icon_cloud;
        display.drawBitmap(xIcon, yIcon, iconBitmap, iconSize, iconSize, SSD1306_WHITE);

        String desc = valid ? DisplayI18n::weatherDescription(data.weather_code, ru) : DisplayI18n::text(DisplayI18n::TextKey::NoData, ru);
        int descW = measureUtf8Width(desc, false);
        int xDesc = xRightEdge - descW;
        int yDesc = yIcon + iconSize + 1;
        drawUtf8TopLeft(xDesc, yDesc, desc, false);

        // 3. Main Temperature, shrunk to size 2 when it would reach the icon or the description
        String tempValueStr = valid ? (config.round_temps ? String((int)round(data.temp)) : String(data.temp, 1)) : "--";
        int xStartTemp = 5;
        int degreeGap = 2;
        int fitGap = 3;

        int tempSize = 3;
        display.setFont();
        display.setTextSize(tempSize);
        display.getTextBounds(tempValueStr.c_str(), 0, 0, &x1, &y1, &w, &h);
        int digitsRight = xStartTemp + (int)w - tempSize - 1;
        int degreeRight = xStartTemp + (int)w + degreeGap + 12 - 1;
        int yTempBottom = yMiddleStart + (middleHeight - (int)h) / 2 + (int)h - 1;
        bool hitsIcon = degreeRight >= xIcon - fitGap;
        bool hitsDesc = yTempBottom >= yDesc && digitsRight >= xDesc - fitGap;
        if (hitsIcon || hitsDesc) {
            tempSize = 2;
            display.setTextSize(tempSize);
            display.getTextBounds(tempValueStr.c_str(), 0, 0, &x1, &y1, &w, &h);
        }

        int yTemp = yMiddleStart + ((middleHeight - (int)h) / 2);
        display.setCursor(xStartTemp, yTemp);
        display.print(tempValueStr);
        display.setTextSize(1);

        int xDegree = xStartTemp + (int)w + degreeGap;
        if (tempSize == 3) display.drawBitmap(xDegree, yTemp, degree_icon, 12, 12, SSD1306_WHITE);
        else display.drawBitmap(xDegree, yTemp, degree_icon_medium, 8, 8, SSD1306_WHITE);

        // 4. Footer Stats
        int yFooter = 56;
        int count = weatherKeyCount > 3 ? 3 : weatherKeyCount;
        drawWeatherRow(count, yFooter);
    } else {
        // 1. Main Temperature and Icon
        int numberX = 3;
        int topY = 3;
        int iconSize = 24;

        display.setTextSize(3);
        String tempValueStr = valid ? (config.round_temps ? String((int)round(data.temp)) : String(data.temp, 1)) : "--";
        display.getTextBounds(tempValueStr.c_str(), 0, 0, &x1, &y1, &w, &h);
        int numberW = (int)w;
        int numberH = (int)h;

        String desc = valid ? DisplayI18n::weatherDescription(data.weather_code, ru) : DisplayI18n::text(DisplayI18n::TextKey::NoData, ru);
        if (!ru) desc.toUpperCase();
        int descW = measureUtf8Width(desc, true);

        int columnW = max(numberW, max(iconSize, descW));
        int numberLeft = numberX + (columnW - numberW) / 2;

        display.setFont();
        display.setTextSize(3);
        display.setCursor(numberLeft, topY);
        display.print(tempValueStr);
        display.setTextSize(1);

        int degreeSize = 12;
        display.drawBitmap(numberLeft + numberW + 2, topY, degree_icon, degreeSize, degreeSize, SSD1306_WHITE);

        int iconY = topY + numberH + 5;
        int iconX = numberX + (columnW - iconSize) / 2;
        const unsigned char* iconBitmap = valid ? getWeatherBitmap(data.weather_code, data.is_day) : icon_cloud;
        display.drawBitmap(iconX, iconY, iconBitmap, iconSize, iconSize, SSD1306_WHITE);

        // 2. Weather Description
        drawUtf8TopLeft(numberX + (columnW - descW) / 2, iconY + iconSize + 2, desc, true);
        display.setFont();

        // 3. Selected values
        drawWeatherList();
    }
}

void drawAQIScreen(const Config& config, const AirQualityData& data, const String& currentTime) {
    display.clearDisplay();

    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setTextSize(1);
    display.setFont(); 
    
    int16_t x1, y1;
    uint16_t w, h;
    
    bool valid = (data.aqi != -1);

    bool showHeader = config.aqi_show_header;

    String aqiKeys[6];
    int aqiKeyCount = 0;
    for (int i = 0; i < 6; i++) {
        if (config.aqi_values[i].length() > 0) aqiKeys[aqiKeyCount++] = config.aqi_values[i];
    }

    auto aqiIconFor = [&](const String& key) -> const unsigned char* {
        if (key == "pm25") return icon_small_particles;
        if (key == "pm10") return icon_big_particles;
        if (key == "no2") return icon_no2;
        if (key == "co") return icon_co;
        if (key == "co2") return icon_co2;
        if (key == "so2") return icon_so2;
        if (key == "o3") return icon_o3;
        if (key == "dust") return icon_dust;
        if (key == "uv") return icon_uv;
        if (key == "ch4") return icon_ch4;
        return icon_small_particles;
    };

    auto aqiHasUgUnit = [&](const String& key) -> bool {
        return key == "pm25" || key == "pm10" || key == "no2" || key == "co" || key == "so2" || key == "o3" || key == "dust";
    };

    auto aqiValueFor = [&](const String& key) -> float {
        if (key == "pm25") return data.pm25;
        if (key == "pm10") return data.pm10;
        if (key == "no2") return data.no2;
        if (key == "co") return data.co;
        if (key == "co2") return data.co2;
        if (key == "so2") return data.so2;
        if (key == "o3") return data.o3;
        if (key == "dust") return data.dust;
        if (key == "uv") return data.uv;
        if (key == "ch4") return data.ch4;
        return NAN;
    };

    auto drawAqiHeaderRow = [&](int position, const String& key, int y) {
        float rawVal = aqiValueFor(key);
        String val = (!valid || isnan(rawVal)) ? "--" : String((int)round(rawVal));
        bool hasUnit = aqiHasUgUnit(key);
        display.getTextBounds(val.c_str(), 0, 0, &x1, &y1, &w, &h);
        int totalWidth = 8 + 2 + w + (hasUnit ? 1 + 8 : 0);
        int xIcon;
        if (position == 0) xIcon = 2;
        else if (position == 1) xIcon = (display.width() / 2) - (totalWidth / 2);
        else xIcon = display.width() - totalWidth - 2;
        display.drawBitmap(xIcon, y, aqiIconFor(key), 8, 8, SSD1306_WHITE);
        int xText = xIcon + 8 + 2;
        display.setCursor(xText, y + 1);
        display.print(val);
        if (hasUnit) {
            display.drawBitmap(xText + w + 1, y + 1, icon_ug, 8, 8, SSD1306_WHITE);
        }
    };

    auto drawAqiList = [&]() {
        int margin = 3;
        int rowH = 8;
        int xIcon = display.width() - margin - rowH;
        float gap = (float)(display.height() - 2 * margin - aqiKeyCount * rowH) / (aqiKeyCount + 1);
        for (int i = 0; i < aqiKeyCount; i++) {
            int y = (int)round(margin + gap * (i + 1) + rowH * i);
            const String& key = aqiKeys[i];
            float rawVal = aqiValueFor(key);
            String val = (!valid || isnan(rawVal)) ? "--" : String((int)round(rawVal));
            bool hasUnit = aqiHasUgUnit(key);
            display.getTextBounds(val.c_str(), 0, 0, &x1, &y1, &w, &h);
            int xUnit = xIcon - 5 - 8;
            int textRightEdge = (hasUnit ? xUnit : xIcon) - 5;
            int xText = textRightEdge - w;
            display.setCursor(xText, y + 1);
            display.print(val);
            if (hasUnit) {
                display.drawBitmap(xUnit, y + 1, icon_ug, 8, 8, SSD1306_WHITE);
            }
            display.drawBitmap(xIcon, y, aqiIconFor(key), 8, 8, SSD1306_WHITE);
        }
    };

    bool ru = DisplayI18n::isRussian(config.display_lang.c_str());

    if (showHeader) {
        // 1. Header
        display.setTextSize(1);
        String cityStr = valid ? config.city : DisplayI18n::text(DisplayI18n::TextKey::NoLocation, ru);

        int yHeader = 2;

        display.getTextBounds(currentTime.c_str(), 0, 0, &x1, &y1, &w, &h);
        int xTime = display.width() - w - 2;

        int cityMaxWidth = xTime - 2 - 3;
        bool cityTrimmed = false;
        cityStr = trimUtf8ToWidth(cityStr, cityMaxWidth, false, cityTrimmed, 8);
        int cityW = measureUtf8Width(cityStr, false);
        drawUtf8TopLeft(2, yHeader, cityStr, false);
        if (cityTrimmed) {
            display.drawBitmap(2 + cityW, yHeader, icon_dots, 8, 8, SSD1306_WHITE);
        }

        display.setFont();
        display.setTextSize(1);
        display.setCursor(xTime, yHeader);
        display.print(currentTime);

        int ySeparator = 14;
        display.drawFastHLine(0, ySeparator, display.width(), SSD1306_WHITE);

        // 2. Main AQI Value and Status Icon
        int yMiddleStart = 18;
        int middleHeight = 35;

        display.setTextSize(3);
        String aqiStr = valid ? String(data.aqi) : "--";

        display.getTextBounds(aqiStr.c_str(), 0, 0, &x1, &y1, &w, &h);
        int yAqi = yMiddleStart + ((middleHeight - h) / 2);
        int xStartAqi = 5;

        display.setCursor(xStartAqi, yAqi);
        display.print(aqiStr);

        display.setTextSize(1);
        int xLabel = xStartAqi + w + 4;

        display.setCursor(xLabel, yAqi);
        display.print(config.aqi_type);

        display.setCursor(xLabel, yAqi + 9);
        display.print("AQI");

        int iconSize = 24;
        int rightMargin = 5;
        int xRightEdge = display.width() - rightMargin;
        int xIcon = xRightEdge - iconSize;
        int yIcon = yMiddleStart + 1;

        const unsigned char* aqiIcon = valid ? getAQIBitmap(data.aqi, config.aqi_type == "EU") : icon_neutral;
        display.drawBitmap(xIcon, yIcon, aqiIcon, iconSize, iconSize, SSD1306_WHITE);

        // 3. Status Description
        String desc = valid ? DisplayI18n::translateAqiStatus(data.status.c_str(), ru) : DisplayI18n::text(DisplayI18n::TextKey::NoData, ru);
        int descW = measureUtf8Width(desc, false);
        int xDesc = xRightEdge - descW;
        int yDesc = yIcon + iconSize + 1;
        drawUtf8TopLeft(xDesc, yDesc, desc, false);

        // 4. Footer Stats
        int yFooter = 56;
        int count = aqiKeyCount > 3 ? 3 : aqiKeyCount;
        for (int i = 0; i < count; i++) drawAqiHeaderRow(i, aqiKeys[i], yFooter);
    } else {
        // 1. Main AQI Value and Type Label
        int numberX = 3;
        int topY = 3;

        String aqiStr = valid ? String(data.aqi) : "--";

        display.setTextSize(3);
        display.getTextBounds(aqiStr.c_str(), 0, 0, &x1, &y1, &w, &h);
        display.setCursor(numberX, topY);
        display.print(aqiStr);

        display.setTextSize(1);
        int xLabel = numberX + (int)w + 4;
        display.setCursor(xLabel, topY);
        display.print(config.aqi_type);
        display.setCursor(xLabel, topY + 9);
        display.print("AQI");

        int numberW = (int)w;
        int iconSize = 24;
        int iconY = topY + h + 5;
        int iconX = numberX + (numberW - iconSize) / 2;
        const unsigned char* aqiIcon = valid ? getAQIBitmap(data.aqi, config.aqi_type == "EU") : icon_neutral;
        display.drawBitmap(iconX, iconY, aqiIcon, iconSize, iconSize, SSD1306_WHITE);

        // 2. Status Description
        String desc = valid ? DisplayI18n::translateAqiStatus(data.status.c_str(), ru) : DisplayI18n::text(DisplayI18n::TextKey::NoData, ru);
        if (!ru) desc.toUpperCase();
        int descW = measureUtf8Width(desc, true);
        drawUtf8TopLeft(numberX + (numberW - descW) / 2, iconY + iconSize + 2, desc, true);
        display.setFont();

        // 3. Selected values
        drawAqiList();
    }
}

void drawDaylightScreen(const Config& config, const DaylightData& data) {
    bool ru = DisplayI18n::isRussian(config.display_lang.c_str());
    if (data.sunrise_mins == -1) {
        drawInfoScreen(icon_error, DisplayI18n::text(DisplayI18n::TextKey::NoDaylightData, ru)); 
        return; 
    }

    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);

    time_t now = time(nullptr);
    struct tm timeinfo;
    localtime_r(&now, &timeinfo);
    int currentMins = timeinfo.tm_hour * 60 + timeinfo.tm_min;

    // 1. Calculate Day/Night state and progress
    bool isDay = (currentMins >= data.sunrise_mins && currentMins < data.sunset_mins);
    int progress = 0;
    int mins_left = 0;

    if (isDay) {
        int total_daylight = data.sunset_mins - data.sunrise_mins;
        int daylight_passed = currentMins - data.sunrise_mins;
        if (total_daylight > 0) progress = (daylight_passed * 100) / total_daylight;
        mins_left = data.sunset_mins - currentMins;
    } else {
        int total_night = (1440 - data.sunset_mins) + data.sunrise_mins;
        int night_passed = (currentMins >= data.sunset_mins) ? 
                           (currentMins - data.sunset_mins) : 
                           ((1440 - data.sunset_mins) + currentMins);

        if (total_night > 0) progress = (night_passed * 100) / total_night;
        mins_left = total_night - night_passed;
    }

    // 2. Assign Times and Icons
    int leftMins = isDay ? data.sunrise_mins : data.sunset_mins;
    int rightMins = isDay ? data.sunset_mins : data.sunrise_mins;
    int centerMins = isDay ? data.noon_mins : (data.noon_mins + 720) % 1440; 
    int displayLengthMins = isDay ? data.length_mins : (1440 - data.length_mins); 
    
    const unsigned char* leftIcon = isDay ? icon_sun_rise : icon_sun_set;
    const unsigned char* rightIcon = isDay ? icon_sun_set : icon_sun_rise;
    const unsigned char* centerIcon = isDay ? icon_sun : icon_moon;

    // 3. Layout Positioning 
    int iconY = config.daylight_minimal ? 14 : 2; 
    int textY = iconY + 24 + 4;

    int16_t x1, y1; uint16_t w, h;

    // 4. Main Icons
    display.drawBitmap(19 - 12, iconY, leftIcon, 24, 24, 1);
    display.drawBitmap(64 - 12, iconY, centerIcon, 24, 24, 1);
    display.drawBitmap(110 - 12, iconY, rightIcon, 24, 24, 1);

    // 5. Main Times
    display.setFont(); 
    display.setTextSize(1);
    
    String leftStr = formatMinsFromMidnight(leftMins, config.time_format, false);
    display.getTextBounds(leftStr.c_str(), 0, 0, &x1, &y1, &w, &h);
    display.setCursor(19 - (w / 2), textY);
    display.print(leftStr);

    String centerStr = formatMinsFromMidnight(centerMins, config.time_format, false);
    display.getTextBounds(centerStr.c_str(), 0, 0, &x1, &y1, &w, &h);
    display.setCursor(64 - (w / 2), textY);
    display.print(centerStr);

    String rightStr = formatMinsFromMidnight(rightMins, config.time_format, false);
    display.getTextBounds(rightStr.c_str(), 0, 0, &x1, &y1, &w, &h);
    display.setCursor(110 - (w / 2), textY);
    display.print(rightStr);

    if (config.daylight_minimal) {
        return;
    }

    // 6. Progress Bar
    display.drawRect(2, 45, 124, 6, 1);
    int fillW = (int)((constrain(progress, 0, 100) / 100.0) * 120);
    if (fillW > 0) display.fillRect(4, 47, fillW, 2, 1);

    // 7. Progress Percentage
    String progStr = String(progress) + "%";
    display.getTextBounds(progStr.c_str(), 0, 0, &x1, &y1, &w, &h);
    display.setCursor(64 - (w / 2), 55);
    display.print(progStr);

    // 8. Secondary Bottom Text
    String lengthStr = String(DisplayI18n::formatDurationCompact(displayLengthMins, ru).c_str());
    drawUtf8TopLeft(2, 55, lengthStr, false);

    String timeLeftStr = String(DisplayI18n::formatDurationCompact(mins_left, ru).c_str());
    int timeLeftW = measureUtf8Width(timeLeftStr, false);
    drawUtf8TopLeft(126 - timeLeftW, 55, timeLeftStr, false);
}

void drawMoonScreen(const Config& config, const MoonData& data) {
    bool ru = DisplayI18n::isRussian(config.display_lang.c_str());
    if (data.fracillum == -1) {
        drawInfoScreen(icon_error, DisplayI18n::text(DisplayI18n::TextKey::NoMoonData, ru));
        return;
    }

    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setTextSize(1);
    display.setFont();

    int16_t x1, y1; uint16_t w, h;
    bool isMinimal = config.moon_minimal;

    // 1. Phase Name
    String phaseStr = ru ? String(DisplayI18n::translateMoonPhaseUpper(data.curphase.c_str(), true)) : data.curphase;
    if (!ru) phaseStr.toUpperCase();
    int phaseW = measureUtf8Width(phaseStr, false);
    drawUtf8TopLeft((128 - phaseW) / 2, 55, phaseStr, false);
    display.setFont();
    display.setTextSize(1);

    int cx = 64;
    int cy = 31;
    int r = 17;

    if (!isMinimal) {
        // 2. Illumination
        String illumStr = String(data.fracillum) + "%";
        display.getTextBounds(illumStr.c_str(), 0, 0, &x1, &y1, &w, &h);
        display.setCursor((128 - w) / 2, 2);
        display.print(illumStr);

        // 3. Moonrise
        String riseStr = (data.rise_mins != -1) ? formatMinsFromMidnight(data.rise_mins, config.time_format) : "--:--";
        display.setCursor(6, 29);
        display.print(riseStr);
        display.drawBitmap(17, 21, icon_up, 7, 4, 1);

        // 4. Moonset
        String setStr = (data.set_mins != -1) ? formatMinsFromMidnight(data.set_mins, config.time_format) : "--:--";
        display.setCursor(92, 29);
        display.print(setStr);
        display.drawBitmap(103, 21, icon_down, 7, 4, 1);
    } else {
        cy = 27; 
        r = 22;  
    }

    // 5. Moon
    float f = data.fracillum / 100.0;

    bool isWaxing = (data.curphase.indexOf("Wax") >= 0 || data.curphase.indexOf("First") >= 0 || data.curphase.indexOf("New") >= 0);
    
    display.fillCircle(cx, cy, r, SSD1306_WHITE);

    if (isWaxing) {
        display.fillRect(cx - r, cy - r, r, 2 * r + 1, SSD1306_BLACK);
    } else {
        display.fillRect(cx, cy - r, r + 1, 2 * r + 1, SSD1306_BLACK);
    }

    int ew = round(r * fabsf(1.0f - 2.0f * f));

    int ellipseColor = (f <= 0.5) ? SSD1306_BLACK : SSD1306_WHITE;

    for (int y = -r; y <= r; y++) {
        int dx = (ew * sqrt(r * r - y * y)) / r;
        display.drawFastHLine(cx - dx, cy + y, dx * 2 + 1, ellipseColor);
    }

    display.drawCircle(cx, cy, r, SSD1306_WHITE);
}

void drawIssScreen(const Config& config, const IssData& data) {
    static const int maxTrackPoints = 256;
    static uint8_t trackX[maxTrackPoints];
    static uint8_t trackY[maxTrackPoints];
    static int trackCount = 0;
    static long trackStartTs = 0;
    static long trackEndTs = 0;

    bool ru = DisplayI18n::isRussian(config.display_lang.c_str());
    if (!isIssValid(data)) {
        trackCount = 0;
        drawInfoScreen(icon_error, DisplayI18n::text(DisplayI18n::TextKey::NoIssData, ru));
        return;
    }

    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setTextSize(1);
    display.setFont(&Picopixel);

    int16_t x1, y1; uint16_t w, h;

    float issLat, issLon;
    getIssCurrentPosition(data, issLat, issLon);
    String latStr = String(issLat, 2);
    String lonStr = String(issLon, 2);

    String location = getIssLocationName(data);
    location.toUpperCase();

    bool isMiles = (data.units == "miles");
    String labels[3] = {
        DisplayI18n::text(isMiles ? DisplayI18n::TextKey::AltMi : DisplayI18n::TextKey::AltKm, ru),
        DisplayI18n::text(isMiles ? DisplayI18n::TextKey::SpdMph : DisplayI18n::TextKey::SpdKmh, ru),
        DisplayI18n::text(isMiles ? DisplayI18n::TextKey::DistMi : DisplayI18n::TextKey::DistKm, ru)
    };
    String values[3] = {
        String((int)round(data.altitude)),
        String((int)round(data.velocity)),
        String((int)round(issDistanceFrom(data, config.latitude, config.longitude)))
    };

    auto trimToWidth = [&](String& text, int maxW) -> bool {
        display.getTextBounds(text.c_str(), 0, 0, &x1, &y1, &w, &h);
        if ((int)w <= maxW) return false;
        while (text.length() > 0) {
            text = text.substring(0, text.length() - 1);
            text.trim();
            display.getTextBounds(text.c_str(), 0, 0, &x1, &y1, &w, &h);
            if ((int)w + 8 <= maxW) break;
        }
        return true;
    };

    auto printCentered = [&](const String& text, int centerX, int y) {
        display.getTextBounds(text.c_str(), 0, 0, &x1, &y1, &w, &h);
        display.setCursor(centerX - (int)w / 2 - x1, y);
        display.print(text);
    };

    if (config.iss_mode == "text") {
        const int columnX[3] = {26, 64, 102};

        // 1. Country/ocean headline
        const int nameY = 6;
        String name = location.length() > 0 ? location : String(DisplayI18n::text(DisplayI18n::TextKey::IssTracker, ru));
        bool nameTrimmed = false;
        name = trimUtf8ToWidth(name, 124, false, nameTrimmed, 8);
        int nameW = measureUtf8Width(name, false);
        int nameX = (128 - (nameW + (nameTrimmed ? 8 : 0))) / 2;
        drawUtf8TopLeft(nameX, nameY, name, false);
        if (nameTrimmed) display.drawBitmap(nameX + nameW, nameY, icon_dots, 8, 8, SSD1306_WHITE);

        // 2. Coordinates
        display.setFont();
        printCentered(latStr, columnX[0], 24);
        printCentered(lonStr, columnX[2], 24);
        const char* latLbl = DisplayI18n::text(DisplayI18n::TextKey::Lat, ru);
        const char* lonLbl = DisplayI18n::text(DisplayI18n::TextKey::Lon, ru);
        drawUtf8Baseline(columnX[0] - measureUtf8Width(latLbl, true) / 2, 38, latLbl, true);
        drawUtf8Baseline(columnX[2] - measureUtf8Width(lonLbl, true) / 2, 38, lonLbl, true);
        display.drawBitmap(columnX[1] - 8, 23, icon_iss, 16, 16, SSD1306_WHITE);

        // 3. Altitude, speed, distance
        for (int i = 0; i < 3; i++) {
            display.setFont();
            printCentered(values[i], columnX[i], 47);
            int lblW = measureUtf8Width(labels[i], true);
            drawUtf8Baseline(columnX[i] - lblW / 2, 61, labels[i], true);
        }
        return;
    }

    const int mapX = 1;
    const int mapY = 11;
    const int mapW = 84;
    const int mapH = 42;
    const int headerBaseline = 6;
    const int coordsBaseline = 61;
    const int statsX = 92;

    auto toMapX = [&](float lon) { return mapX + constrain((int)((lon + 180.0f) / 360.0f * mapW), 0, mapW - 1); };
    auto toMapY = [&](float lat) { return mapY + constrain((int)((90.0f - lat) / 180.0f * mapH), 0, mapH - 1); };

    // 1. Country/ocean header
    String header = location.length() > 0 ? location : String(DisplayI18n::text(DisplayI18n::TextKey::IssTracker, ru));
    const int headerMaxW = mapW + 2;
    bool headerTrimmed = false;
    header = trimUtf8ToWidth(header, headerMaxW, true, headerTrimmed, 8);
    int headerTextW = measureUtf8Width(header, true);
    int headerW = headerTextW + (headerTrimmed ? 8 : 0);
    int headerX = mapX - 1 + (headerMaxW - headerW) / 2;
    drawUtf8Baseline(headerX, headerBaseline, header, true);
    if (headerTrimmed) display.drawBitmap(headerX + headerTextW, headerBaseline - 6, icon_dots, 8, 8, SSD1306_WHITE);
    display.setFont(&Picopixel);

    // 2. World map
    display.drawRect(mapX - 1, mapY - 1, mapW + 2, mapH + 2, SSD1306_WHITE);
    display.drawBitmap(mapX, mapY, img_world_map, mapW, mapH, SSD1306_WHITE);

    // 3. Ground track (current pass)
    float elapsedMin = min((millis() - data.fetched_at_ms) / 60000.0f, 15.0f);
    long nowTs = data.timestamp + (long)(elapsedMin * 60.0f);
    if (trackCount == 0 || nowTs < trackStartTs || nowTs >= trackEndTs) {
        trackCount = 0;
        float startMin, endMin;
        if (getIssPassWindow(data, elapsedMin, startMin, endMin)) {
            float trackLat, trackLon;
            for (float t = startMin; t <= endMin && trackCount < maxTrackPoints; t += ISS_PASS_STEP_MIN) {
                issPredictPosition(data, t, trackLat, trackLon);
                uint8_t px = toMapX(trackLon);
                uint8_t py = toMapY(trackLat);
                if (trackCount > 0 && trackX[trackCount - 1] == px && trackY[trackCount - 1] == py) continue;
                trackX[trackCount] = px;
                trackY[trackCount] = py;
                trackCount++;
            }
            trackStartTs = data.timestamp + (long)(startMin * 60.0f);
            trackEndTs = data.timestamp + (long)((endMin + ISS_PASS_STEP_MIN) * 60.0f);
        }
    }
    for (int i = 0; i < trackCount; i++) {
        display.drawPixel(trackX[i], trackY[i], SSD1306_INVERSE);
    }

    // 4. ISS marker
    int ix = toMapX(issLon);
    int iy = toMapY(issLat);
    display.fillCircle(ix, iy, 4, SSD1306_BLACK);
    display.drawCircle(ix, iy, 3, SSD1306_WHITE);
    if (data.is_daylight) display.fillCircle(ix, iy, 1, SSD1306_WHITE);

    // 5. Coordinates
    const int coordsGap = 6;
    display.getTextBounds(latStr.c_str(), 0, 0, &x1, &y1, &w, &h);
    int latW = w;
    display.getTextBounds(lonStr.c_str(), 0, 0, &x1, &y1, &w, &h);
    int lonW = w;
    int coordsX = mapX + (mapW - (latW + coordsGap + lonW)) / 2;
    display.setCursor(coordsX, coordsBaseline);
    display.print(latStr);
    display.setCursor(coordsX + latW + coordsGap, coordsBaseline);
    display.print(lonStr);

    // 6. Stats column: altitude, speed, distance
    for (int i = 0; i < 3; i++) {
        int rowY = 3 + i * 21;

        drawUtf8Baseline(statsX, rowY + 5, labels[i], true);

        display.setFont();
        display.setTextSize(1);
        display.setCursor(statsX, rowY + 8);
        display.print(values[i]);
    }
}

void drawPopulationScreen(const Config& config, const PopulationData& data) {
    bool ru = DisplayI18n::isRussian(config.display_lang.c_str());
    if (data.world_pop_base == -1 && data.country_pop_base == -1) {
        drawInfoScreen(icon_error, DisplayI18n::text(DisplayI18n::TextKey::NoPopulaceData, ru));
        return;
    }

    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setTextSize(1);
    display.setFont();
    
    int16_t x1, y1; uint16_t w, h;
    bool showW = config.pop_show_world && data.world_year > 0;
    bool showC = config.pop_show_country && data.country_year > 0;

    auto formatPop = [](long long num) -> String {
        String str = String(num);
        int p = str.length() - 3;
        while (p > 0) { str = str.substring(0, p) + "," + str.substring(p); p -= 3; }
        return str;
    };
    
    if (showW && showC) {
        long long liveW = getLivePopulation(data.world_pop_base, data.world_growth, data.world_year);
        long long liveC = getLivePopulation(data.country_pop_base, data.country_growth, data.country_year);
                
        // 1. World Icon & Label
        display.drawBitmap(8, 4, icon_world, 16, 16, 1);
        const char* worldLabel = DisplayI18n::text(DisplayI18n::TextKey::World, ru);
        int worldW = measureUtf8Width(worldLabel, false);
        drawUtf8TopLeft(16 - (worldW / 2), 21, worldLabel, false);
        display.setFont();
        display.setTextSize(1);

        // 2. Country Icon & Label
        String cCode = config.country_code; 
        cCode.toUpperCase();
        if(cCode.length() > 2) cCode = cCode.substring(0, 2);
        
        display.drawBitmap(9, 36, icon_location, 13, 16, 1);
        display.getTextBounds(cCode.c_str(), 0, 0, &x1, &y1, &w, &h);
        display.setCursor(16 - (w / 2), 53); 
        display.print(cCode);
        
        // 3. World Population
        String popWStr = formatPop(liveW);
        display.getTextBounds(popWStr.c_str(), 0, 0, &x1, &y1, &w, &h);
        
        int w_world_pop = w;
        int world_pop_x = 126 - w_world_pop;          
        int world_icon_x = world_pop_x - 12;         
        int center_ref = world_icon_x + (12 + w_world_pop) / 2; 

        display.drawBitmap(world_icon_x, 6, icon_people, 8, 8, 1);
        display.setCursor(world_pop_x, 7); 
        display.print(popWStr);

        // 4. World Growth 
        String grWStr = (data.world_growth > 0 ? "+" : "") + String(data.world_growth, 2) + "%";
        display.getTextBounds(grWStr.c_str(), 0, 0, &x1, &y1, &w, &h);
        int gr_w_icon_x = center_ref - (12 + w) / 2;
        display.drawBitmap(gr_w_icon_x, 18, (data.world_growth >= 0 ? icon_up_arrow : icon_down_arrow), 8, 8, 1);
        display.setCursor(gr_w_icon_x + 12, 19); 
        display.print(grWStr);

        // 5. Country Population
        String popCStr = formatPop(liveC);
        display.getTextBounds(popCStr.c_str(), 0, 0, &x1, &y1, &w, &h);
        int ctr_pop_icon_x = center_ref - (12 + w) / 2;
        display.drawBitmap(ctr_pop_icon_x, 38, icon_people, 8, 8, 1);
        display.setCursor(ctr_pop_icon_x + 12, 39); 
        display.print(popCStr);

        // 6. Country Growth
        String grCStr = (data.country_growth > 0 ? "+" : "") + String(data.country_growth, 2) + "%";
        display.getTextBounds(grCStr.c_str(), 0, 0, &x1, &y1, &w, &h);
        int gr_c_icon_x = center_ref - (12 + w) / 2;
        display.drawBitmap(gr_c_icon_x, 50, (data.country_growth >= 0 ? icon_up_arrow : icon_down_arrow), 8, 8, 1);
        display.setCursor(gr_c_icon_x + 12, 51); 
        display.print(grCStr);

    } else if (showW || showC) {
        long long base = showW ? data.world_pop_base : data.country_pop_base;
        double growth = showW ? data.world_growth : data.country_growth;
        int year = showW ? data.world_year : data.country_year;
        
        long long liveP = getLivePopulation(base, growth, year);
        String title = showW ? String(DisplayI18n::text(DisplayI18n::TextKey::World, ru)) : config.country; 

        // 1. Title Setup & Truncation
        bool titleTrimmed = false;
        title = trimUtf8ToWidth(title, 128, false, titleTrimmed, 8);

        // 2. Main Icon & Centered Title
        const unsigned char* mainIcon = showW ? icon_world : icon_location;
        int iconW = showW ? 16 : 13;

        display.drawBitmap((128 - iconW) / 2, 6, mainIcon, iconW, 16, 1);

        int titleTextW = measureUtf8Width(title, false);
        int titleX = (128 - (titleTextW + (titleTrimmed ? 8 : 0))) / 2;
        drawUtf8TopLeft(titleX, 23, title, false);
        if (titleTrimmed) {
            display.drawBitmap(titleX + titleTextW, 23, icon_dots, 8, 8, SSD1306_WHITE);
        }
        display.setFont();
        display.setTextSize(1);

        // 3. Population Count
        String popStr = formatPop(liveP);
        display.getTextBounds(popStr.c_str(), 0, 0, &x1, &y1, &w, &h);
        int popBlockW = 12 + w; 
        int popIconX = (128 - popBlockW) / 2;
        
        display.drawBitmap(popIconX, 36, icon_people, 8, 8, 1);
        display.setCursor(popIconX + 12, 37); 
        display.print(popStr);

        // 4. Growth Percentage
        String grStr = (growth > 0 ? "+" : "") + String(growth, 2) + "%";
        display.getTextBounds(grStr.c_str(), 0, 0, &x1, &y1, &w, &h);
        int grBlockW = 12 + w;
        int grIconX = (128 - grBlockW) / 2;
        
        display.drawBitmap(grIconX, 50, (growth >= 0 ? icon_up_arrow : icon_down_arrow), 8, 8, 1);
        display.setCursor(grIconX + 12, 51); 
        display.print(grStr);
    }
}

void drawCryptoScreen(const Config& config, const CryptoData& data) {
    if (!data.updated) {
        drawInfoScreen(icon_error, DisplayI18n::text(DisplayI18n::TextKey::NoCryptoData, russianDisplay));
        return;
    }

    display.clearDisplay();

    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setTextSize(1);
    display.setFont();

    int16_t x1, y1; uint16_t w, h;

    // 1. Symbol
    display.setTextSize(3);
    display.setCursor(4, 6);
    display.print(data.symbol);

    // 2. Full Name
    if (config.crypto_fn) {
        display.setTextSize(1);
        String displayName = data.name;
        displayName.toUpperCase();
        display.getTextBounds(displayName.c_str(), 0, 0, &x1, &y1, &w, &h);
        bool nameTrimmed = false;
        if ((int)w > 120) {
            for (int i = displayName.length(); i > 0; i--) {
                String trunc = displayName.substring(0, i);
                display.getTextBounds(trunc.c_str(), 0, 0, &x1, &y1, &w, &h);
                if ((int)w + 8 <= 120) {
                    displayName = trunc;
                    nameTrimmed = true;
                    break;
                }
            }
        }
        display.setCursor(4, 32);
        display.print(displayName);
        if (nameTrimmed) {
            display.drawBitmap(4 + w, 32, icon_dots, 8, 8, SSD1306_WHITE);
        }
    }

    // 3. Price
    display.setTextSize(2);
    display.setCursor(4, 44);
    display.print("$" + String(data.price_usd));

    // 4. Arrow & Percentage
    bool isPositive = (data.percent_change_24h >= 0);
    const unsigned char* arrowIcon = isPositive ? icon_arrow_up : icon_arrow_down;
    display.drawBitmap(102, 3, arrowIcon, 15, 15, 1);

    display.setTextSize(1);
    display.setCursor(95, 22);
    String trendPrefix = isPositive ? "+" : ""; 
    display.print(trendPrefix + String(data.percent_change_24h, 1) + "%");
}

void drawCurrencyScreen(const Config& config, const CurrencyData& data, int multiplier) {
    if (!data.updated) {
        drawInfoScreen(icon_error, DisplayI18n::text(DisplayI18n::TextKey::NoCurrencyData, russianDisplay));
        return;
    }

    display.clearDisplay();

    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setTextSize(1);
    display.setFont();

    int16_t x1, y1; uint16_t w, h;

    // 1. Base Currency Symbol
    display.setTextSize(3);
    display.setCursor(4, 6);
    display.print(data.base);

    // 2. Full Currency Name
    if (config.currency_fn) {
        String fullName = "Unknown";
        for (auto c : allCurrencies) {
            if (data.base.equalsIgnoreCase(c.code)) {
                fullName = c.name;
                break;
            }
        }
        display.setTextSize(1);
        fullName.toUpperCase();
        display.getTextBounds(fullName.c_str(), 0, 0, &x1, &y1, &w, &h);
        bool nameTrimmed = false;
        if ((int)w > 120) {
            for (int i = fullName.length(); i > 0; i--) {
                String trunc = fullName.substring(0, i);
                display.getTextBounds(trunc.c_str(), 0, 0, &x1, &y1, &w, &h);
                if ((int)w + 8 <= 120) {
                    fullName = trunc;
                    nameTrimmed = true;
                    break;
                }
            }
        }
        display.setCursor(4, 32);
        display.print(fullName);
        if (nameTrimmed) {
            display.drawBitmap(4 + w, 32, icon_dots, 8, 8, SSD1306_WHITE);
        }
    }

    // 3. Calculate Rate & Decimals using the passed Multiplier
    float displayRate = data.rate * multiplier;
    int decimals = (displayRate < 10.0) ? 3 : (displayRate < 100.0) ? 2 : (displayRate < 1000.0) ? 1 : 0;

    // 4. Rate and Target Currency
    display.setTextSize(2);
    display.setCursor(4, 44);
    display.print(String(displayRate, decimals) + " " + data.target);

    // 5. Context helper & Equals sign
    display.setTextSize(1);
    String topText = String(multiplier) + " " + data.base;
    uint16_t wTop, hTop;
    display.getTextBounds(topText, 0, 0, &x1, &y1, &wTop, &hTop);
    int topTextX = 128 - wTop - 4;
    display.setCursor(topTextX, 8); 
    display.print(topText);

    String eqText = "=";
    uint16_t wEq, hEq;
    display.getTextBounds(eqText, 0, 0, &x1, &y1, &wEq, &hEq);
    int centerOfTopText = topTextX + (wTop / 2);
    display.setCursor(centerOfTopText - (wEq / 2), 19); 
    display.print(eqText);
}

void drawStockScreen(const Config& config, const StockData& data) {
    if (!data.updated) {
        drawInfoScreen(icon_error, DisplayI18n::text(DisplayI18n::TextKey::NoStockData, russianDisplay));
        return;
    }

    display.clearDisplay();

    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setTextSize(1);
    display.setFont();

    int16_t x1, y1; uint16_t w, h;

    // 1. Symbol
    display.setTextSize(3);
    display.setCursor(4, 6);
    display.print(data.symbol);

    // 2. Company Name
    if (config.stock_fn) {
        display.setTextSize(1);
        String displayName = data.name;
        displayName.toUpperCase();
        display.getTextBounds(displayName.c_str(), 0, 0, &x1, &y1, &w, &h);
        bool nameTrimmed = false;
        if ((int)w > 120) {
            for (int i = displayName.length(); i > 0; i--) {
                String trunc = displayName.substring(0, i);
                display.getTextBounds(trunc.c_str(), 0, 0, &x1, &y1, &w, &h);
                if ((int)w + 8 <= 120) {
                    displayName = trunc;
                    nameTrimmed = true;
                    break;
                }
            }
        }
        display.setCursor(4, 32);
        display.print(displayName);
        if (nameTrimmed) {
            display.drawBitmap(4 + w, 32, icon_dots, 8, 8, SSD1306_WHITE);
        }
    }

    // 3. Price
    display.setTextSize(2);
    display.setCursor(4, 44);
    display.print("$" + String(data.price));

    // 4. Arrow & Percentage
    bool isPositive = (data.percent_change >= 0);
    const unsigned char* arrowIcon = isPositive ? icon_arrow_up : icon_arrow_down;
    display.drawBitmap(102, 3, arrowIcon, 15, 15, 1);

    display.setTextSize(1);
    display.setCursor(95, 22);
    String trendPrefix = isPositive ? "+" : ""; 
    display.print(trendPrefix + String(data.percent_change, 1) + "%");
}

void drawPcScreen(const PcStats& pcStats) {
    bool isInvalid = (isnan(pcStats.cpu_percent) || pcStats.cpu_percent == 0) && (isnan(pcStats.mem_percent) || pcStats.mem_percent == 0); 

    if (isInvalid) {
        drawInfoScreen(icon_monitor, DisplayI18n::text(DisplayI18n::TextKey::NoPc, russianDisplay)); 
        return; 
    }

    display.clearDisplay();

    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setTextSize(1);
    display.setFont(); 

    const int barX = 20;
    const int barW = 86;
    const int barH = 6;
    
    const int fillXOffset = 2;       
    const int fillYOffset = 2;       
    const int maxFillW = barW - 4;
    const int fillH = 2;
    const int textX = 110;

    auto drawInfilledBar = [&](int y, float percent) {
        display.drawRect(barX, y, barW, barH, 1);
        int fillW = (int)((constrain(percent, 0, 100) / 100.0) * maxFillW);
        if (fillW > 0) {
            display.fillRect(barX + fillXOffset, y + fillYOffset, fillW, fillH, 1);
        }
    };

    // 1. CPU
    display.drawBitmap(0, 0, icon_cpu_percent, 16, 16, 1);
    drawInfilledBar(5, pcStats.cpu_percent);
    display.setCursor(textX, 4);
    display.print(String((int)round(pcStats.cpu_percent)) + "%");

    // 2. RAM
    display.drawBitmap(0, 16, icon_ram_percent, 16, 16, 1);
    drawInfilledBar(21, pcStats.mem_percent);
    display.setCursor(textX, 20);
    display.print(String((int)round(pcStats.mem_percent)) + "%");

    // 3. Disk
    display.drawBitmap(0, 32, icon_disk_percent, 16, 16, 1);
    drawInfilledBar(37, pcStats.disk_percent);
    display.setCursor(textX, 36);
    display.print(String((int)round(pcStats.disk_percent)) + "%");

    // 4. Download
    display.drawBitmap(0, 48, icon_net_down, 16, 16, 1); 
    
    float netPercent = (pcStats.net_down_kb / 5120.0) * 100.0;
    drawInfilledBar(53, netPercent);
    
    display.setCursor(textX, 52);
    
    if (pcStats.net_down_kb >= 1024) {
        display.print(String((int)round(pcStats.net_down_kb / 1024.0)) + "M");
    } else if (pcStats.net_down_kb >= 100) {
        display.print("<1M");
    } else {
        display.print(String((int)pcStats.net_down_kb) + "K");
    }
}

void drawMediaScreen(const PcMedia& media) {
    bool isInvalid = (media.status.length() == 0 || media.name.length() == 0 || media.author.length() == 0 || media.name.equalsIgnoreCase("Unknown"));

    if (isInvalid) {
        drawInfoScreen(icon_note, DisplayI18n::text(DisplayI18n::TextKey::NoMedia, russianDisplay)); 
        return; 
    }

    display.clearDisplay();

    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setTextSize(1);
    display.setFont(); 

    display.drawBitmap(2, 4, icon_note, 32, 32, 1);

    String statusRaw = media.status;
    statusRaw.toUpperCase();
    if (statusRaw == "") statusRaw = "STOPPED";
    String statusDisp = DisplayI18n::translateMediaStatus(statusRaw.c_str(), russianDisplay);
    
    int statusW = measureUtf8Width(statusDisp, true);
    drawUtf8Baseline(18 - (statusW / 2), 46, statusDisp, true);

    const unsigned char* iconBits = icon_stop;
    if (statusRaw == "PLAYING") iconBits = icon_play;
    if (statusRaw == "PAUSED")  iconBits = icon_pause;
    display.drawBitmap(14, 52, iconBits, 8, 8, 1);

    auto drawSmartText = [&](String text, int x, int &y, bool isSmall, int maxLines) {
        if (text == "") return;
        
        String lines[8] = {"", "", "", "", "", "", "", ""}; 
        int lineCount = 0;
        int start = 0;
        int maxWidth = 82; 
        
        while (start < (int)text.length()) {
            int spaceIdx = text.indexOf(' ', start);
            if (spaceIdx == -1) spaceIdx = text.length();
            String word = text.substring(start, spaceIdx);
            
            String testLine = lines[lineCount].length() == 0 ? word : lines[lineCount] + " " + word;
            int testW = measureUtf8Width(testLine, isSmall);
            
            if (testW > maxWidth) {
                if (lines[lineCount].length() == 0) {
                    lines[lineCount++] = word; 
                } else {
                    lineCount++;
                    if (lineCount < maxLines) lines[lineCount] = word;
                }
                if (lineCount == maxLines) break; 
            } else {
                lines[lineCount] = testLine;
            }
            start = spaceIdx + 1;
        }
        if (lineCount < maxLines && lines[lineCount].length() > 0) lineCount++;
        
        bool lastLineTrimmed = false;
        if (start < (int)text.length() && lineCount == maxLines) {
            lastLineTrimmed = true;
            String& lastLine = lines[maxLines - 1];
            while (lastLine.length() > 0) {
                int lw = measureUtf8Width(lastLine, isSmall);
                if (lw + 8 <= maxWidth) break;
                int lastSpace = lastLine.lastIndexOf(' ');
                if (lastSpace == -1) popUtf8Char(lastLine);
                else lastLine = lastLine.substring(0, lastSpace);
            }
        }

        for (int i = 0; i < lineCount; i++) {
            bool isLastLine = (i == lineCount - 1);
            int lw = measureUtf8Width(lines[i], isSmall);
            if (isSmall) {
                y += 5;
                drawUtf8Baseline(x, y, lines[i], true);
                if (lastLineTrimmed && isLastLine) {
                    display.drawBitmap(x + lw, y - 6, icon_dots, 8, 8, SSD1306_WHITE);
                }
                y += 1;
            } else {
                drawUtf8TopLeft(x, y, lines[i], false);
                if (lastLineTrimmed && isLastLine) {
                    display.drawBitmap(x + lw, y, icon_dots, 8, 8, SSD1306_WHITE);
                }
                y += 8 + 1;
            }
        }
        y += 6;
    };

    int cursorY = 4;

    String trackName = media.name;
    if (!hasNonAscii(trackName)) trackName.toUpperCase();

    String albumName = media.album;
    String albumUpper = albumName;
    albumUpper.toUpperCase();
    bool hasAlbum = (albumName.length() > 0 && albumUpper != "UNKNOWN");
    if (!hasNonAscii(albumName)) albumName.toUpperCase();

    int reservedForAuthor = 15;
    int reservedForAlbum = hasAlbum ? 12 : 0;

    int trackAvailY = 64 - cursorY - reservedForAuthor - reservedForAlbum;
    int maxTrackLines = max(1, trackAvailY / 9);
    drawSmartText(trackName, 44, cursorY, false, maxTrackLines);

    int authorAvailY = 64 - cursorY - reservedForAlbum;
    int maxAuthorLines = max(1, authorAvailY / 9);
    drawSmartText(media.author, 44, cursorY, false, maxAuthorLines);

    if (hasAlbum) {
        int albumAvailY = 64 - cursorY;
        int maxAlbumLines = max(1, albumAvailY / 6);
        drawSmartText(albumName, 44, cursorY, true, maxAlbumLines);
    }
}

void drawBambuScreen(const BambuData& data) {
    bool isInvalid = (data.status == "SYNCING" || data.status.length() == 0);

    if (isInvalid) {
        drawInfoScreen(icon_printer, DisplayI18n::text(DisplayI18n::TextKey::NoPrinter, russianDisplay)); 
        return; 
    }

    display.clearDisplay();

    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setTextSize(1);
    display.setFont(); 

    String status = data.status;
    status.toUpperCase();
    bool isIdle = (status == "IDLE" || status == "FINISH" || status == "FINISHED" || status == "FAILED");

    if (isIdle) {
        // 1. Printer Icon & IDLE Text (Left side)
        display.drawBitmap(22, 9, icon_printer, 32, 32, 1);
        
        const char* idleLbl = DisplayI18n::text(DisplayI18n::TextKey::Idle, russianDisplay);
        int idleW = measureUtf8Width(idleLbl, false);
        drawUtf8TopLeft(38 - idleW / 2, 45, idleLbl, false);
        display.setFont();

        display.setTextSize(2);

        // 2. Nozzle Temp (Top Right)
        String n_val = String((int)round(data.nozzle_temp));
        int n_circle_x = 79 + (n_val.length() * 12) + 5; 
        
        display.drawBitmap(65, 17, icon_nozzle, 8, 8, 1);
        display.setCursor(79, 13);
        display.print(n_val);
        display.drawCircle(n_circle_x, 16, 3, SSD1306_WHITE); 

        // 3. Bed Temp (Bottom Right)
        String b_val = String((int)round(data.bed_temp));
        int b_circle_x = 79 + (b_val.length() * 12) + 5;
        
        display.drawBitmap(65, 41, icon_bed, 8, 8, 1);
        display.setCursor(79, 37);
        display.print(b_val);
        display.drawCircle(b_circle_x, 40, 3, SSD1306_WHITE);

        return;
    }
    
    display.setTextSize(1);
    display.setFont();

    int16_t x1, y1;
    uint16_t w, h;

    // 1. Icons
    display.drawBitmap(4, 4, icon_nozzle, 8, 8, 1);
    display.drawBitmap(4, 16, icon_bed, 8, 8, 1);
    display.drawBitmap(116, 4, icon_part_fan, 8, 8, 1);
    display.drawBitmap(116, 16, icon_aux_fan, 8, 8, 1);

    // 2. Temperatures (Smart Slash Alignment)
    String n_lhs = String((int)round(data.nozzle_temp));
    String n_rhs = "/" + String((int)round(data.nozzle_target)) + " C";
    String b_lhs = String((int)round(data.bed_temp));
    String b_rhs = "/" + String((int)round(data.bed_target)) + " C";

    uint16_t w_n_lhs, w_b_lhs;
    display.getTextBounds(n_lhs.c_str(), 0, 0, &x1, &y1, &w_n_lhs, &h);
    display.getTextBounds(b_lhs.c_str(), 0, 0, &x1, &y1, &w_b_lhs, &h);

    int startX = 16; 
    int x_slash = startX + max(w_n_lhs, w_b_lhs);

    display.setCursor(x_slash - w_n_lhs, 4);
    display.print(n_lhs + n_rhs);

    display.setCursor(x_slash - w_b_lhs, 16);
    display.print(b_lhs + b_rhs);

    // 3. Fans (Right Alignment)
    String p_fan = String(data.fan_part) + "%";
    String a_fan = String(data.fan_aux) + "%";

    display.getTextBounds(p_fan.c_str(), 0, 0, &x1, &y1, &w, &h);
    display.setCursor(116 - 4 - w, 4);
    display.print(p_fan);

    display.getTextBounds(a_fan.c_str(), 0, 0, &x1, &y1, &w, &h);
    display.setCursor(116 - 4 - w, 16);
    display.print(a_fan);

    // 4. File Name (Center Alignment & Truncation)
    String fileName = data.file_name;
    
    if (fileName.length() == 0 || fileName.equalsIgnoreCase("None")) {
        fileName = DisplayI18n::text(DisplayI18n::TextKey::Idle, russianDisplay);
    }
        
    int maxWidth = 120; 
    display.getTextBounds(fileName.c_str(), 0, 0, &x1, &y1, &w, &h);
    
    if (w > maxWidth) {
        String trunc;
        for (int i = 1; i <= fileName.length() / 2; i++) {
            int leftLen = (fileName.length() / 2) - i;
            int rightLen = fileName.length() - (fileName.length() / 2) - i;
            trunc = fileName.substring(0, leftLen) + "..." + fileName.substring(fileName.length() - rightLen);
            
            display.getTextBounds(trunc.c_str(), 0, 0, &x1, &y1, &w, &h);
            if (w <= maxWidth) {
                fileName = trunc;
                break;
            }
        }
    }
    
    display.getTextBounds(fileName.c_str(), 0, 0, &x1, &y1, &w, &h);
    int cursorX = (128 - w) / 2;
    
    display.setCursor(cursorX, 31);
    display.print(fileName);

    // 5. Progress Bar
    display.drawRect(4, 43, 120, 6, 1);
    int fillW = (int)((constrain(data.progress, 0, 100) / 100.0) * 116);
    if (fillW > 0) display.fillRect(6, 45, fillW, 2, 1);

    // 6. Stats
    String progStr = String(data.progress) + "%";
    String layerStr = String(data.layer) + "/" + String(data.total_layers);
    String timeStr = String(data.time_left) + DisplayI18n::text(DisplayI18n::TextKey::UnitMinShort, russianDisplay);

    display.setCursor(4, 53);
    display.print(progStr);

    display.getTextBounds(layerStr.c_str(), 0, 0, &x1, &y1, &w, &h);
    display.setCursor(64 - (w / 2), 53);
    display.print(layerStr);

    int timeW = measureUtf8Width(timeStr, false);
    drawUtf8TopLeft(128 - 4 - timeW, 53, timeStr, false);
}

void drawFlightScreen(const Config& config, const FlightData& data) {
    bool ru = DisplayI18n::isRussian(config.display_lang.c_str());
    const float kmPerNauticalMile = 1.852f;

    // Altitude string in the configured units
    auto formatAltitude = [&](float altitudeFt) -> String {
        if (isnan(altitudeFt)) return "--";
        if (config.flight_units == "metric") return String((int)round(altitudeFt * 0.3048)) + " " + DisplayI18n::text(DisplayI18n::TextKey::UnitM, ru);
        return String((int)round(altitudeFt)) + " " + DisplayI18n::text(DisplayI18n::TextKey::UnitFt, ru);
    };

    // Velocity string in the configured units
    auto formatVelocity = [&](float velocityKt) -> String {
        if (isnan(velocityKt)) return "--";
        if (config.flight_units == "metric") return String((int)round(velocityKt * kmPerNauticalMile)) + " " + DisplayI18n::text(DisplayI18n::TextKey::UnitKmh, ru);
        return String((int)round(velocityKt)) + " " + DisplayI18n::text(DisplayI18n::TextKey::UnitKt, ru);
    };

    // Accented Latin codepoint -> closest plain-ASCII letter
    auto mapAccentedChar = [](uint32_t cp) -> String {
        switch (cp) {
            case 0xC0: case 0xC1: case 0xC2: case 0xC3: case 0xC4: case 0xC5:
            case 0x100: case 0x102: case 0x104: return "A";
            case 0xE0: case 0xE1: case 0xE2: case 0xE3: case 0xE4: case 0xE5:
            case 0x101: case 0x103: case 0x105: return "a";
            case 0xC7: case 0x106: case 0x108: case 0x10A: case 0x10C: return "C";
            case 0xE7: case 0x107: case 0x109: case 0x10B: case 0x10D: return "c";
            case 0xC8: case 0xC9: case 0xCA: case 0xCB:
            case 0x112: case 0x114: case 0x116: case 0x118: case 0x11A: return "E";
            case 0xE8: case 0xE9: case 0xEA: case 0xEB:
            case 0x113: case 0x115: case 0x117: case 0x119: case 0x11B: return "e";
            case 0xCC: case 0xCD: case 0xCE: case 0xCF:
            case 0x128: case 0x12A: case 0x12C: case 0x12E: case 0x130: return "I";
            case 0xEC: case 0xED: case 0xEE: case 0xEF:
            case 0x129: case 0x12B: case 0x12D: case 0x12F: case 0x131: return "i";
            case 0xD1: case 0x143: case 0x145: case 0x147: return "N";
            case 0xF1: case 0x144: case 0x146: case 0x148: return "n";
            case 0xD2: case 0xD3: case 0xD4: case 0xD5: case 0xD6: case 0xD8:
            case 0x14C: case 0x14E: case 0x150: return "O";
            case 0xF2: case 0xF3: case 0xF4: case 0xF5: case 0xF6: case 0xF8:
            case 0x14D: case 0x14F: case 0x151: return "o";
            case 0xD9: case 0xDA: case 0xDB: case 0xDC:
            case 0x168: case 0x16A: case 0x16C: case 0x16E: case 0x170: case 0x172: return "U";
            case 0xF9: case 0xFA: case 0xFB: case 0xFC:
            case 0x169: case 0x16B: case 0x16D: case 0x16F: case 0x171: case 0x173: return "u";
            case 0xDD: case 0x176: case 0x178: return "Y";
            case 0xFD: case 0xFF: case 0x177: return "y";
            case 0xD0: return "D";
            case 0xF0: return "d";
            case 0xDE: return "Th";
            case 0xFE: return "th";
            case 0xDF: return "ss";
            case 0xC6: return "AE";
            case 0xE6: return "ae";
            case 0x152: return "OE";
            case 0x153: return "oe";
            case 0x160: return "S";
            case 0x161: return "s";
            case 0x179: case 0x17B: case 0x17D: return "Z";
            case 0x17A: case 0x17C: case 0x17E: return "z";
            case 0x141: return "L";
            case 0x142: return "l";
            case 0x158: return "R";
            case 0x159: return "r";
            case 0x164: return "T";
            case 0x165: return "t";
            case 0x11E: return "G";
            case 0x11F: return "g";
            default: return "";
        }
    };

    // Strips/transliterates non-ASCII text (city names etc.) to what the OLED font can render
    auto sanitizeAscii = [&](const String& input) -> String {
        String out;
        out.reserve(input.length());

        for (size_t i = 0; i < input.length();) {
            uint8_t c = (uint8_t)input[i];

            if (c < 0x80) {
                out += (char)c;
                i++;
                continue;
            }

            uint32_t codepoint = 0;
            int extraBytes;
            if ((c & 0xE0) == 0xC0) { codepoint = c & 0x1F; extraBytes = 1; }
            else if ((c & 0xF0) == 0xE0) { codepoint = c & 0x0F; extraBytes = 2; }
            else if ((c & 0xF8) == 0xF0) { codepoint = c & 0x07; extraBytes = 3; }
            else { i++; continue; }  // stray continuation byte on its own

            size_t seqLen = 1;
            bool valid = true;
            for (int b = 0; b < extraBytes; b++) {
                if (i + seqLen >= input.length()) { valid = false; break; }
                uint8_t cont = (uint8_t)input[i + seqLen];
                if ((cont & 0xC0) != 0x80) { valid = false; break; }
                codepoint = (codepoint << 6) | (cont & 0x3F);
                seqLen++;
            }
            if (!valid) { i++; continue; }

            out += mapAccentedChar(codepoint);  // "" for anything with no ASCII fallback
            i += seqLen;
        }

        return out;
    };

    // Nudges apart colliding radar badges (index 0 = fixed center dot), drops what still doesn't fit
    auto resolveRadarOverlaps = [](int* xs, int* ys, const int* boxW, const int* topOffset, const int* bottomOffset, bool* dropped, int count, int screenMinX, int screenMaxX, int screenMinY, int screenMaxY) {
        const int passes = 4;
        for (int pass = 0; pass < passes; pass++) {
            for (int i = 1; i < count; i++) {
                for (int j = 0; j < i; j++) {
                    float dx = xs[i] - xs[j];

                    int topI = ys[i] + topOffset[i], bottomI = ys[i] + bottomOffset[i];
                    int topJ = ys[j] + topOffset[j], bottomJ = ys[j] + bottomOffset[j];
                    float centerI = (topI + bottomI) / 2.0f, centerJ = (topJ + bottomJ) / 2.0f;

                    if (fabs(dx) < 0.01 && fabs(centerI - centerJ) < 0.01) {
                        dx = (i % 2 == 0) ? 1.0f : -1.0f;
                    }

                    float overlapY = min(bottomI, bottomJ) - max(topI, topJ);
                    float overlapX = (boxW[i] + boxW[j]) / 2.0f - fabs(dx);

                    if (overlapX > 0 && overlapY > 0) {
                        if (overlapX < overlapY) {
                            xs[i] += (int)round((dx >= 0 ? 1.0f : -1.0f) * (overlapX + 1));
                        } else {
                            float dir = (centerI >= centerJ) ? 1.0f : -1.0f;
                            ys[i] += (int)round(dir * (overlapY + 1));
                        }
                    }
                }
            }
        }

        for (int i = 1; i < count; i++) {
            // Nudge badges that poke out of the radar frame back inside instead of dropping them
            int left = xs[i] - boxW[i] / 2;
            int right = xs[i] + boxW[i] / 2;
            if (left < screenMinX) xs[i] += screenMinX - left;
            else if (right > screenMaxX) xs[i] -= right - screenMaxX;
            int top = ys[i] + topOffset[i];
            int bottom = ys[i] + bottomOffset[i];
            if (top < screenMinY) ys[i] += screenMinY - top;
            else if (bottom > screenMaxY) ys[i] -= bottom - screenMaxY;
            top = ys[i] + topOffset[i];
            bottom = ys[i] + bottomOffset[i];

            // The closest aircraft always stays, so a non-empty radar never renders blank
            if (i == 1) continue;

            for (int j = 0; j < i; j++) {
                if (dropped[j]) continue;
                int topJ = ys[j] + topOffset[j], bottomJ = ys[j] + bottomOffset[j];
                bool yOverlap = min(bottom, bottomJ) - max(top, topJ) > 0;
                if (fabs(xs[i] - xs[j]) < (boxW[i] + boxW[j]) / 2.0f && yOverlap) {
                    dropped[i] = true;
                    break;
                }
            }
        }
    };

    if (config.flight_mode == "closest") {
        if (data.closest.callsign.length() == 0) {
            drawInfoScreen(icon_error, DisplayI18n::text(DisplayI18n::TextKey::NoAircraft, russianDisplay));
            return;
        }

        const FlightAircraft& ac = data.closest;

        display.clearDisplay();
        display.setTextColor(SSD1306_WHITE);
        display.setTextWrap(false);
        display.setFont();

        int16_t x1, y1; uint16_t w, h;

        // 1. Header
        String originCode = ac.has_route ? ac.origin_code : "N/A";
        String destCode = ac.has_route ? ac.destination_code : "N/A";

        display.setTextSize(2);
        display.setCursor(2, 1);
        display.print(originCode);

        display.getTextBounds(destCode.c_str(), 0, 0, &x1, &y1, &w, &h);
        display.setCursor(126 - w, 1);
        display.print(destCode);

        display.setTextSize(1);

        // Trims text (+ icon_dots ellipsis) to fit half the screen width
        auto trimToHalfScreen = [&](String text) -> String {
            const int maxWidth = 64;
            display.getTextBounds(text.c_str(), 0, 0, &x1, &y1, &w, &h);
            if ((int)w <= maxWidth) return text;

            while (text.length() > 0) {
                text = text.substring(0, text.length() - 1);
                display.getTextBounds(text.c_str(), 0, 0, &x1, &y1, &w, &h);
                if ((int)w + 8 <= maxWidth) return text;
            }
            return "";
        };

        // 2. City names
        if (ac.has_route && data.origin_city.length() > 0) {
            String origin = sanitizeAscii(data.origin_city);
            String trimmed = trimToHalfScreen(origin);
            display.setCursor(2, 17);
            display.print(trimmed);
            if (trimmed != origin) {
                display.getTextBounds(trimmed.c_str(), 0, 0, &x1, &y1, &w, &h);
                display.drawBitmap(2 + w, 17, icon_dots, 8, 8, SSD1306_WHITE);
            }
        }
        if (ac.has_route && data.destination_city.length() > 0) {
            String dest = sanitizeAscii(data.destination_city);
            String trimmed = trimToHalfScreen(dest);
            display.getTextBounds(trimmed.c_str(), 0, 0, &x1, &y1, &w, &h);
            int startX = 126 - w - (trimmed != dest ? 8 : 0);
            display.setCursor(startX, 17);
            display.print(trimmed);
            if (trimmed != dest) {
                display.drawBitmap(startX + w, 17, icon_dots, 8, 8, SSD1306_WHITE);
            }
        }

        // 3. Plane icon
        display.drawBitmap(58, 2, icon_plane, 12, 12, SSD1306_WHITE);

        // Draws one icon + value + identifier row
        auto drawRow = [&](int y, const unsigned char* icon, int iw, int ih, const String& leftVal, const String& rightVal, bool appendDegree = false) {
            display.drawBitmap(3, y, icon, iw, ih, SSD1306_WHITE);
            drawUtf8TopLeft(11, y, leftVal, false);

            if (appendDegree) {
                int lw = measureUtf8Width(leftVal, false);
                display.drawBitmap(11 + lw + 1, y, degree_icon_small, 4, 4, SSD1306_WHITE);
            }

            display.setFont();
            display.setTextSize(1);
            String trimmedRight = trimToHalfScreen(rightVal);
            bool rightTrimmed = (trimmedRight != rightVal);
            display.getTextBounds(trimmedRight.c_str(), 0, 0, &x1, &y1, &w, &h);
            int rightX = 125 - w - (rightTrimmed ? 8 : 0);
            display.setCursor(rightX, y);
            display.print(trimmedRight);
            if (rightTrimmed) {
                display.drawBitmap(rightX + w, y, icon_dots, 8, 8, SSD1306_WHITE);
            }
        };

        String trackStr = isnan(ac.track_deg) ? "--" : String((int)round(ac.track_deg));
        float distanceVal = (config.flight_units == "metric") ? ac.distance_km : (ac.distance_km / kmPerNauticalMile);
        String distanceStr = (distanceVal < 10 ? String(distanceVal, 2) : String((int)round(distanceVal))) + " " +
            DisplayI18n::text(config.flight_units == "metric" ? DisplayI18n::TextKey::UnitKm : DisplayI18n::TextKey::UnitNm, ru);

        String manufacturer = sanitizeAscii(data.aircraft_manufacturer);
        String aircraftType = sanitizeAscii(data.aircraft_type);
        String icao24 = ac.icao24;
        icao24.toUpperCase();
        String registration = ac.registration;
        registration.toUpperCase();
        String typeDesignator = ac.type_designator;
        typeDesignator.toUpperCase();
        String originCountry = ac.origin_country;
        originCountry.toUpperCase();
        String destCountry = ac.destination_country;
        destCountry.toUpperCase();
        String squawk = ac.squawk;

        // 4. Field grid
        String rightItems[8];
        int itemCount = 0;
        if (ac.has_route && originCountry.length() > 0 && destCountry.length() > 0) {
            rightItems[itemCount++] = originCountry + "-" + destCountry;
        }
        if (ac.callsign.length() > 0) rightItems[itemCount++] = ac.callsign;
        if (manufacturer.length() > 0) rightItems[itemCount++] = manufacturer;
        if (aircraftType.length() > 0) rightItems[itemCount++] = aircraftType;
        if (icao24.length() > 0) rightItems[itemCount++] = icao24;
        if (typeDesignator.length() > 0) rightItems[itemCount++] = typeDesignator;
        if (registration.length() > 0) rightItems[itemCount++] = registration;
        if (squawk.length() > 0) rightItems[itemCount++] = squawk;
        if (itemCount > 4) itemCount = 4;

        String rowRight[4] = {"", "", "", ""};
        int startRow = 4 - itemCount;
        for (int k = 0; k < itemCount; k++) rowRight[startRow + k] = rightItems[k];

        drawRow(29, icon_flight_e, 7, 5, formatVelocity(ac.velocity_kt), rowRight[0]);
        drawRow(38, icon_flight_n, 5, 7, formatAltitude(ac.altitude_ft), rowRight[1]);
        drawRow(47, icon_flight_ne, 5, 5, distanceStr, rowRight[2]);
        drawRow(56, icon_flight_sw, 5, 5, trackStr, rowRight[3], true);
        return;
    }

    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);

    int16_t x1, y1; uint16_t w, h;

    const int centerX = 64;
    const int radarTop = 4;
    const int radarBottom = 62;
    const int radarLeft = 3;
    const int radarRight = 124;
    const int centerY = (radarTop + radarBottom) / 2;

    // 1. Radius scale bar
    String radiusLabel = (config.flight_units == "metric")
        ? String((int)floor(config.flight_radius_nm * kmPerNauticalMile)) + DisplayI18n::text(DisplayI18n::TextKey::UnitKm, ru)
        : String(config.flight_radius_nm) + DisplayI18n::text(DisplayI18n::TextKey::UnitNm, ru);
    int radW = measureUtf8Width(radiusLabel, true);
    int labelHalfW = radW / 2 + 3;

    display.drawFastHLine(0, 2, centerX - labelHalfW, SSD1306_WHITE);
    display.drawFastHLine(centerX + labelHalfW, 2, 128 - (centerX + labelHalfW), SSD1306_WHITE);
    display.fillTriangle(0, 2, 2, 0, 2, 4, SSD1306_WHITE);
    display.fillTriangle(127, 2, 125, 0, 125, 4, SSD1306_WHITE);
    display.drawFastVLine(centerX - labelHalfW, 1, 3, SSD1306_WHITE);
    display.drawFastVLine(centerX + labelHalfW, 1, 3, SSD1306_WHITE);
    drawUtf8Baseline(centerX - radW / 2, 5, radiusLabel, true);

    // 2. Center dot
    const int centerDotHalf = 2;
    display.fillCircle(centerX, centerY, 1, SSD1306_WHITE);

    if (data.aircraft_count == 0) {
        drawInfoScreen(icon_error, DisplayI18n::text(DisplayI18n::TextKey::NoAircraft, russianDisplay));
        return;
    }

    // Badge text for a given info option
    auto textFor = [&](const String& info, const FlightAircraft& ac) -> String {
        if (info == "callsign") {
            return ac.callsign;
        } else if (info == "altitude") {
            return isnan(ac.altitude_ft) ? "--" : String((int)round(config.flight_units == "metric" ? ac.altitude_ft * 0.3048 : ac.altitude_ft)) +
                DisplayI18n::text(config.flight_units == "metric" ? DisplayI18n::TextKey::UnitM : DisplayI18n::TextKey::UnitFt, ru);
        } else if (info == "velocity") {
            return isnan(ac.velocity_kt) ? "--" : String((int)round(config.flight_units == "metric" ? ac.velocity_kt * kmPerNauticalMile : ac.velocity_kt)) +
                (config.flight_units == "metric" ? (ru ? "кмч" : "kmh") : DisplayI18n::text(DisplayI18n::TextKey::UnitKt, ru));
        } else if (info == "distance") {
            float distanceVal = (config.flight_units == "metric") ? ac.distance_km : (ac.distance_km / kmPerNauticalMile);
            return (distanceVal < 10 ? String(distanceVal, 1) : String((int)round(distanceVal))) +
                DisplayI18n::text(config.flight_units == "metric" ? DisplayI18n::TextKey::UnitKm : DisplayI18n::TextKey::UnitNm, ru);
        } else if (info == "route") {
            return ac.has_route ? (ac.origin_code + "-" + ac.destination_code) : "--";
        } else if (info == "track") {
            return isnan(ac.track_deg) ? "--" : String((int)round(ac.track_deg));
        } else if (info == "type") {
            return ac.type_designator.length() > 0 ? ac.type_designator : "--";
        }
        return "";
    };

    // 3. Aircraft badge positions + collision boxes
    const int maxSlots = MAX_RADAR_AIRCRAFT + 1;
    int xs[maxSlots];
    int ys[maxSlots];
    int boxW[maxSlots];
    int topOffset[maxSlots];
    int bottomOffset[maxSlots];
    bool dropped[maxSlots] = {false};
    String primaries[maxSlots];
    String secondaries[maxSlots];
    bool secondaryVisible[maxSlots] = {false};

    xs[0] = centerX;
    ys[0] = centerY;
    boxW[0] = centerDotHalf * 2;
    topOffset[0] = -centerDotHalf;
    bottomOffset[0] = centerDotHalf;

    int slotCount = 1;

    float cosLat = cos(radians(config.latitude));
    if (fabs(cosLat) < 0.01) cosLat = 0.01;

    const float shortAxisKm = (config.flight_radius_nm * kmPerNauticalMile) / sqrt(5.0f);
    int verticalAvailablePx = min(centerY - radarTop, radarBottom - centerY) - 2;
    float pxPerKm = verticalAvailablePx / shortAxisKm;
    bool hasSecondary = (config.flight_secondary_info != "none");
    const int iconTopMargin = -4;

    for (int i = 0; i < data.aircraft_count; i++) {
        const FlightAircraft& ac = data.aircraft[i];
        int slot = slotCount++;

        float northKm = (ac.lat - config.latitude) * 111.32;
        float eastKm = (ac.lon - config.longitude) * 111.32 * cosLat;

        xs[slot] = centerX + (int)(eastKm * pxPerKm);
        ys[slot] = centerY - (int)(northKm * pxPerKm);

        String primaryRaw = textFor(config.flight_primary_info, ac);
        String secondaryRaw = hasSecondary ? textFor(config.flight_secondary_info, ac) : "";
        bool primaryIsPlaceholder = (primaryRaw == "--");
        bool secondaryIsPlaceholder = hasSecondary && (secondaryRaw == "--");

        String primary;
        String secondary;
        bool slotHasSecondary;
        if (!hasSecondary || (primaryIsPlaceholder != secondaryIsPlaceholder)) {
            primary = (hasSecondary && primaryIsPlaceholder) ? secondaryRaw : primaryRaw;
            slotHasSecondary = false;
        } else {
            primary = primaryRaw;
            secondary = secondaryRaw;
            slotHasSecondary = hasSecondary;
        }
        if (primary.length() > 7) primary = primary.substring(0, 7);

        primaries[slot] = primary;
        secondaries[slot] = secondary;
        secondaryVisible[slot] = slotHasSecondary;
        bool hasPrimary = primary.length() > 0;

        int textW = 0;
        int bottom = 4;

        if (hasPrimary) {
            textW = measureUtf8Width(primaries[slot], true);
            bottom = 5 + 5;
        }

        if (slotHasSecondary) {
            int secW = measureUtf8Width(secondaries[slot], true);
            textW = max(textW, secW);
            bottom = hasPrimary ? (bottom + 1 + 5) : (5 + 5);
        }

        boxW[slot] = textW + 2;
        topOffset[slot] = iconTopMargin;
        bottomOffset[slot] = bottom;
    }

    resolveRadarOverlaps(xs, ys, boxW, topOffset, bottomOffset, dropped, slotCount, radarLeft, radarRight, radarTop, radarBottom);

    // 4. Badges: heading marker, callsign, optional secondary line
    for (int i = 0; i < data.aircraft_count; i++) {
        int slot = i + 1;
        if (dropped[slot]) continue;

        const FlightAircraft& ac = data.aircraft[i];
        int x = xs[slot];
        int y = ys[slot];

        if (isnan(ac.track_deg)) {
            display.drawRect(x - 1, y - 1, 3, 3, SSD1306_WHITE);
        } else {
            float deg = fmod(ac.track_deg, 360.0f);
            if (deg < 0) deg += 360.0f;

            const unsigned char* bmp; int bw, bh;
            if (deg >= 337.5 || deg < 22.5)  { bmp = icon_flight_n;  bw = 5; bh = 7; }
            else if (deg < 67.5)             { bmp = icon_flight_ne; bw = 5; bh = 5; }
            else if (deg < 112.5)            { bmp = icon_flight_e;  bw = 7; bh = 5; }
            else if (deg < 157.5)            { bmp = icon_flight_se; bw = 5; bh = 5; }
            else if (deg < 202.5)            { bmp = icon_flight_s;  bw = 5; bh = 7; }
            else if (deg < 247.5)            { bmp = icon_flight_sw; bw = 5; bh = 5; }
            else if (deg < 292.5)            { bmp = icon_flight_w;  bw = 7; bh = 5; }
            else                             { bmp = icon_flight_nw; bw = 5; bh = 5; }

            display.drawBitmap(x - bw / 2, y - bh / 2, bmp, bw, bh, SSD1306_WHITE);
        }

        bool hasPrimary = primaries[slot].length() > 0;
        int primaryTopY = y + 5;
        int primaryH = 0;

        if (hasPrimary) {
            int pw = measureUtf8Width(primaries[slot], true);
            drawUtf8TopLeft(x - pw / 2, primaryTopY, primaries[slot], true);
            primaryH = 5;
        }

        if (!secondaryVisible[slot]) continue;

        int sw = measureUtf8Width(secondaries[slot], true);
        int secondaryTopY = hasPrimary ? (primaryTopY + primaryH + 1) : primaryTopY;
        drawUtf8TopLeft(x - sw / 2, secondaryTopY, secondaries[slot], true);
    }

    display.setFont();
}

void drawInfoScreen(const unsigned char* image, String text) {
    display.clearDisplay();

    display.setTextColor(SSD1306_WHITE);
    display.setTextWrap(false);
    display.setTextSize(1);
    display.setFont(); 
    
    display.drawRect(1, 1, 126, 62, 1);
    display.drawRect(3, 3, 122, 58, 1);
    
    int16_t x1, y1; 
    uint16_t w, h;

    if (image != nullptr) {
        int textW = measureUtf8Width(text, false);
        int textX = (128 - textW) / 2;
        
        display.drawBitmap(48, 10, image, 32, 32, 1);
        drawUtf8TopLeft(textX, 46, text, false);
    } else if (hasNonAscii(text)) {
        int textW = measureUtf8Width(text, false);
        int textX = (128 - textW) / 2;
        drawUtf8TopLeft(textX, 28, text, false);
    } else {
        display.setTextSize(2);
        
        display.getTextBounds(text.c_str(), 0, 0, &x1, &y1, &w, &h);
        int textX = (128 - w) / 2;
        int textY = (64 - h) / 2;
        
        display.setCursor(textX, textY);
        display.print(text);
    }
}

bool isScreenEnabled(const AppState& state, int screenIndex) {
    const Config& config = state.config;

    switch (screenIndex) {
        case SCREEN_TIME:           return config.show_time;
        case SCREEN_CALENDAR:       return config.show_calendar;
        case SCREEN_WEATHER:        return config.show_weather;
        case SCREEN_AIR_QUALITY:    return config.show_aqi;
        case SCREEN_DAYLIGHT:       return config.show_daylight;
        case SCREEN_MOON:           return config.show_moon;
        case SCREEN_ISS:            return config.show_iss;
        case SCREEN_FLIGHT: {
            if (!config.show_flight) return false;
            if (config.hide_empty_flight) {
                bool isInvalid = (config.flight_mode == "closest") ? (state.flight.closest.callsign.length() == 0) : (state.flight.aircraft_count == 0);
                if (isInvalid) return false;
            }
            return true;
        }
        case SCREEN_POPULATION:     return config.show_population;
        case SCREEN_STOCK:          return config.show_stock;
        case SCREEN_CRYPTO:         return config.show_crypto;
        case SCREEN_CURRENCY:       return config.show_currency;
        case SCREEN_PC_MONITOR: {
            if (!config.show_pc) return false;
            if (config.hide_empty_pc) {
                bool isInvalid = (isnan(state.pc.cpu_percent) || state.pc.cpu_percent == 0) && (isnan(state.pc.mem_percent) || state.pc.mem_percent == 0);
                if (isInvalid) return false;
            }
            return true;
        }
        case SCREEN_PC_MEDIA: {
            if (!config.show_media) return false;
            if (config.hide_empty_media) {
                bool isInvalid = (state.media.status.length() == 0 || state.media.name.length() == 0 || state.media.author.length() == 0 || state.media.name.equalsIgnoreCase("Unknown"));
                if (isInvalid) return false;
            }
            return true;
        }
        case SCREEN_PIXEL_MAC: return config.show_pixel_mac;
        case SCREEN_BAMBU: {
            if (!config.show_bambu) return false;
            if (config.hide_empty_bambu) {
                bool isInvalid = (state.bambu.status == "SYNCING");
                if (isInvalid) return false;
            }
            return true;
        }
        default: return false;
    }
}

void drawScreen(int screenIndex, const AppState& state, int subIndex = 0) {
    switch (screenIndex) {
        case SCREEN_TIME: drawTimeScreen(state.config, getCurrentTimeShort(state.config.time_format), getFullDate(state.config.display_lang)); break;
        case SCREEN_CALENDAR: drawCalendarScreen(state.config, state.calendar); break;
        case SCREEN_WEATHER: drawWeatherScreen(state.config, state.weather, getCurrentTimeShort(state.config.time_format)); break;
        case SCREEN_AIR_QUALITY: drawAQIScreen(state.config, state.aqi, getCurrentTimeShort(state.config.time_format)); break;
        case SCREEN_DAYLIGHT: drawDaylightScreen(state.config, state.daylight); break;
        case SCREEN_MOON: drawMoonScreen(state.config, state.moon); break;
        case SCREEN_ISS: drawIssScreen(state.config, state.iss); break;
        case SCREEN_FLIGHT: drawFlightScreen(state.config, state.flight); break;
        case SCREEN_POPULATION: drawPopulationScreen(state.config, state.population); break;
        case SCREEN_STOCK: drawStockScreen(state.config, state.stocks[subIndex]); break;
        case SCREEN_CRYPTO: drawCryptoScreen(state.config, state.cryptos[subIndex]); break;
        case SCREEN_CURRENCY: drawCurrencyScreen(state.config, state.currencies[subIndex], state.config.currency_multipliers[subIndex]); break;
        case SCREEN_PC_MONITOR: drawPcScreen(state.pc); break;
        case SCREEN_PC_MEDIA: drawMediaScreen(state.media); break;
        case SCREEN_BAMBU: drawBambuScreen(state.bambu); break;
        case SCREEN_PIXEL_MAC: PixelMac::draw(display, pixelMac.current()); break;
    }
}

void drawCurrentScreen(const AppState& state) {
    if (pixelMac.isOverlayActive()) {
        PixelMac::draw(display, pixelMac.current());
        return;
    }
    drawScreen(currentScreen, state, currentSubScreen);
}

int getFirstEnabledScreen(const AppState& state) {
    for (int i = 0; i < NUM_SCREENS; i++) {
        int screenId = state.config.screen_order[i];
        if (isScreenEnabled(state, screenId)) {
            return screenId;
        }
    }
    return state.config.screen_order[0];
}

void jumpToFirstEnabledScreen(const AppState& state) {
    currentScreen = getFirstEnabledScreen(state);
}

void setContrast(bool dim) {
    display.ssd1306_command(SSD1306_SETCONTRAST);
    display.ssd1306_command(dim ? CONTRAST_DIM : CONTRAST_MAX);
}

int getNextAnimationEffect(uint16_t mask) {
    int enabledAnims[10]; int count = 0;
    for (int i = 1; i <= 5; i++) { if (mask & (1 << i)) enabledAnims[count++] = i; }
    if (count == 0) return 0;
    return enabledAnims[random(0, count)];
}

void animateHorizontal(int prev, int pSub, int next, int nSub, const AppState& state) {
    display.clearDisplay(); drawScreen(prev, state, pSub); memcpy(screenBufferOld, display.getBuffer(), 1024);
    display.clearDisplay(); drawScreen(next, state, nSub); memcpy(screenBufferNew, display.getBuffer(), 1024);
    int step = 8;
    for (int offset = 0; offset <= 128; offset += step) {
        uint8_t* displayBuf = display.getBuffer();
        for (int page = 0; page < 8; page++) {
            int start = page * 128;
            if (offset < 128) memcpy(&displayBuf[start], &screenBufferOld[start + offset], 128 - offset);
            if (offset > 0) memcpy(&displayBuf[start + (128 - offset)], &screenBufferNew[start], offset);
        }
        display.display();
    }
}

void animateVertical(int prev, int pSub, int next, int nSub, const AppState& state) {
    display.clearDisplay(); drawScreen(prev, state, pSub); memcpy(screenBufferOld, display.getBuffer(), 1024);
    display.clearDisplay(); drawScreen(next, state, nSub); memcpy(screenBufferNew, display.getBuffer(), 1024);
    for (int step = 0; step <= 8; step++) {
        uint8_t* displayBuf = display.getBuffer();
        for (int page = 0; page < 8; page++) {
            int oldPageIdx = page + step; int newPageIdx = page - (8 - step); int destIndex = page * 128;
            if (oldPageIdx < 8) memcpy(&displayBuf[destIndex], &screenBufferOld[oldPageIdx * 128], 128);
            else if (newPageIdx >= 0) memcpy(&displayBuf[destIndex], &screenBufferNew[newPageIdx * 128], 128);
        }
        display.display(); delay(10);
    }
}

void animateDissolve(int prev, int pSub, int next, int nSub, const AppState& state) {
    display.clearDisplay(); drawScreen(prev, state, pSub); memcpy(screenBufferOld, display.getBuffer(), 1024);
    display.clearDisplay(); drawScreen(next, state, nSub); memcpy(screenBufferNew, display.getBuffer(), 1024);
    uint8_t* displayBuf = display.getBuffer();
    for (int step = 0; step < 8; step++) {
        uint8_t mask = 0;
        switch (step) {
            case 0: mask = 0b10000000; break; case 1: mask = 0b11000000; break; case 2: mask = 0b11100000; break; case 3: mask = 0b11100100; break;
            case 4: mask = 0b11110100; break; case 5: mask = 0b11111100; break; case 6: mask = 0b11111110; break; case 7: mask = 0b11111111; break;
        }
        for (int i = 0; i < 1024; i++) displayBuf[i] = (screenBufferNew[i] & mask) | (screenBufferOld[i] & ~mask);
        display.display(); delay(10);
    }
}

void animateCurtain(int prev, int pSub, int next, int nSub, const AppState& state) {
    display.clearDisplay(); drawScreen(prev, state, pSub); memcpy(screenBufferOld, display.getBuffer(), 1024);
    display.clearDisplay(); drawScreen(next, state, nSub); memcpy(screenBufferNew, display.getBuffer(), 1024);
    int maxRadius = 80; int step = 4; uint8_t* displayBuf = display.getBuffer();
    for (int r = 0; r <= maxRadius; r += step) {
        int startX = 64 - r; if (startX < 0) startX = 0;
        int endX = 64 + r; if (endX > 128) endX = 128;
        for (int x = 0; x < 128; x++) {
            bool insideCurtain = (x >= startX && x < endX);
            for (int page = 0; page < 8; page++) {
                int idx = x + (page * 128); displayBuf[idx] = insideCurtain ? screenBufferNew[idx] : screenBufferOld[idx];
            }
        }
        display.display();
    }
}

void animateBlinds(int prev, int pSub, int next, int nSub, const AppState& state) {
    display.clearDisplay(); drawScreen(prev, state, pSub); memcpy(screenBufferOld, display.getBuffer(), 1024);
    display.clearDisplay(); drawScreen(next, state, nSub); memcpy(screenBufferNew, display.getBuffer(), 1024);
    uint8_t* displayBuf = display.getBuffer();
    memcpy(displayBuf, screenBufferOld, 1024); display.display();
    int blindWidth = 16; int numBlinds = 8; int stepSize = 2;
    for (int progress = 0; progress < blindWidth; progress += stepSize) {
        for (int blind = 0; blind < numBlinds; blind++) {
            int blindStartX = blind * blindWidth;
            for (int i = 0; i < stepSize; i++) {
                int currentX = blindStartX + progress + i; if (currentX >= 128) continue;
                for (int page = 0; page < 8; page++) {
                    int idx = currentX + (page * 128); displayBuf[idx] = screenBufferNew[idx];
                }
            }
        }
        display.display(); delay(5);
    }
}

void animateTransition(int prevScreen, int prevSub, int nextScreen, int nextSub, const AppState& state) {
    int selectedEffect = getNextAnimationEffect(state.config.anim_mask);
    switch (selectedEffect) {
        case ANIM_SLIDE_HORIZONTAL: animateHorizontal(prevScreen, prevSub, nextScreen, nextSub, state); break;
        case ANIM_SLIDE_VERTICAL: animateVertical(prevScreen, prevSub, nextScreen, nextSub, state); break;
        case ANIM_DISSOLVE: animateDissolve(prevScreen, prevSub, nextScreen, nextSub, state); break;
        case ANIM_CURTAIN: animateCurtain(prevScreen, prevSub, nextScreen, nextSub, state); break;
        case ANIM_BLINDS: animateBlinds(prevScreen, prevSub, nextScreen, nextSub, state); break;
        default:
            display.clearDisplay(); drawScreen(nextScreen, state, nextSub); display.display(); break;
    }
}

void switchToNextScreen(const AppState& state) {
    const Config& config = state.config;

    if (currentScreen == SCREEN_STOCK && currentSubScreen + 1 < config.stock_count) {
        currentSubScreen++;
        animateTransition(currentScreen, currentSubScreen - 1, currentScreen, currentSubScreen, state);
        return;
    }
    if (currentScreen == SCREEN_CRYPTO && currentSubScreen + 1 < config.crypto_count) {
        currentSubScreen++;
        animateTransition(currentScreen, currentSubScreen - 1, currentScreen, currentSubScreen, state);
        return;
    }
    if (currentScreen == SCREEN_CURRENCY && currentSubScreen + 1 < config.currency_count) {
        currentSubScreen++;
        animateTransition(currentScreen, currentSubScreen - 1, currentScreen, currentSubScreen, state);
        return;
    }

    int oldScreen = currentScreen;
    int oldSubScreen = currentSubScreen;
    currentSubScreen = 0;

    int currentIndex = 0;
    for (int i = 0; i < NUM_SCREENS; i++) {
        if (config.screen_order[i] == currentScreen) {
            currentIndex = i; break;
        }
    }

    int checkIndex = currentIndex;
    int nextScreenCandidate = currentScreen;
    do {
        checkIndex++;
        if (checkIndex >= NUM_SCREENS) checkIndex = 0;
        int candidateId = config.screen_order[checkIndex];
        if (isScreenEnabled(state, candidateId)) {
            nextScreenCandidate = candidateId;
            break;
        }
    } while (checkIndex != currentIndex);

    if (oldScreen == nextScreenCandidate && oldSubScreen == 0) return;

    animateTransition(oldScreen, oldSubScreen, nextScreenCandidate, 0, state);
    currentScreen = nextScreenCandidate;
}

void switchToPreviousScreen(const AppState& state) {
    const Config& config = state.config;

    if (currentScreen == SCREEN_STOCK && currentSubScreen > 0) {
        currentSubScreen--;
        animateTransition(currentScreen, currentSubScreen + 1, currentScreen, currentSubScreen, state);
        return;
    }
    if (currentScreen == SCREEN_CRYPTO && currentSubScreen > 0) {
        currentSubScreen--;
        animateTransition(currentScreen, currentSubScreen + 1, currentScreen, currentSubScreen, state);
        return;
    }
    if (currentScreen == SCREEN_CURRENCY && currentSubScreen > 0) {
        currentSubScreen--;
        animateTransition(currentScreen, currentSubScreen + 1, currentScreen, currentSubScreen, state);
        return;
    }

    int oldScreen = currentScreen;
    int oldSubScreen = currentSubScreen;

    int currentIndex = 0;
    for (int i = 0; i < NUM_SCREENS; i++) {
        if (config.screen_order[i] == currentScreen) {
            currentIndex = i; break;
        }
    }

    int checkIndex = currentIndex;
    int prevScreenCandidate = currentScreen;
    do {
        checkIndex--;
        if (checkIndex < 0) checkIndex = NUM_SCREENS - 1;
        int candidateId = config.screen_order[checkIndex];
        if (isScreenEnabled(state, candidateId)) {
            prevScreenCandidate = candidateId;
            break;
        }
    } while (checkIndex != currentIndex);

    if (oldScreen == prevScreenCandidate && oldSubScreen == 0) return;

    animateTransition(oldScreen, oldSubScreen, prevScreenCandidate, 0, state);
    currentScreen = prevScreenCandidate;
    currentSubScreen = 0;
}

void handleScreenNavigation(bool goToPrevious) {
    pixelMac.cancelOverlay();
    if (goToPrevious) {
        Serial.println("Double Click: Switching to Previous Screen");
        switchToPreviousScreen(appState);
    } else {
        Serial.println("Single Click: Switching to Next Screen");
        switchToNextScreen(appState);
    }
    lastScreenSwitch = millis();
    if (currentScreen == SCREEN_PIXEL_MAC) pixelMac.triggerManualWink(lastScreenSwitch);
}

void handleSingleClick() {
    handleScreenNavigation(false);
}

void handleDoubleClick() {
    handleScreenNavigation(true);
}

void handleLongPress() {
    pixelMac.cancelOverlay();
    appState.config.screen_auto_cycle = !appState.config.screen_auto_cycle;

    if (appState.config.screen_auto_cycle) {
        Serial.println("Auto Cycle: ENABLED");
        drawInfoScreen(icon_unlock, DisplayI18n::text(DisplayI18n::TextKey::AutoCycleOn, DisplayI18n::isRussian(appState.config.display_lang.c_str())));
    } else {
        Serial.println("Auto Cycle: DISABLED (Screen Locked)");
        drawInfoScreen(icon_lock, DisplayI18n::text(DisplayI18n::TextKey::AutoCycleOff, DisplayI18n::isRussian(appState.config.display_lang.c_str())));
    }
    display.display();
    delay(1000);

    display.clearDisplay();
    drawCurrentScreen(appState);
    display.display();

    lastScreenSwitch = millis();
}

// Тестовые сигналы доступны только в симуляторе. Обычный режим не прерывает просмотр экранов.
void handleDemoClicks() {
    if (button.getNumberClicks() == 3) {
        demoSignals = !demoSignals;
        demoStart = millis();
        // Смена тестового набора не должна сама порождать событие восстановления Wi-Fi.
        const auto step = pixelMac.schedule(demoStart, {}, currentScreen == SCREEN_PIXEL_MAC, true, false);
        lastScreenSwitch += step.pausedMs;
        if (step.restore) {
            display.clearDisplay();
            drawCurrentScreen(appState);
            display.display();
            memcpy(screenBufferNew, display.getBuffer(), sizeof screenBufferNew);
        }
        Serial.println(demoSignals ? "Pixel Mac demo ON" : "Pixel Mac demo OFF");
    } else if (button.getNumberClicks() == 4) {
        auto& enabled = appState.config.pixel_mac_reactions;
        enabled = !enabled;
        Serial.println(enabled ? "Pixel Mac popups ON" : "Pixel Mac popups OFF");
    }
}

PixelMac::Signals simulatedSignals(uint32_t now) {
    PixelMac::Signals s;
    if (!demoSignals) return s;
    const unsigned sec = ((now - demoStart) / 1000) % 72;
    s.hasValidTime = true;
    s.localHour = sec < 12 ? 8 : sec < 54 ? 14 : 23;
    s.weatherFresh = sec < 18;
    s.weatherCode = sec < 6 ? 61 : sec < 12 ? 73 : 0;
    s.tempC = 32;
    s.mediaPlaying = sec >= 18 && sec < 29;
    s.pcFresh = sec >= 19 && sec < 36;
    s.cpuPercent = 95;
    s.bambuConfigured = true;
    s.bambuState = sec < 20 ? PixelMac::BambuIdle :
                   sec < 30 ? PixelMac::BambuRunning :
                   sec < 48 ? PixelMac::BambuFinish :
                   sec < 54 ? PixelMac::BambuRunning : PixelMac::BambuFailed;
    s.wifiConnected = sec < 34 || sec >= 42;
    return s;
}

void setup() {
    Serial.begin(115200);
    delay(100);

    struct tm seedTime = {};
    seedTime.tm_year = 2026 - 1900;
    seedTime.tm_mon = 8;
    seedTime.tm_mday = 11;
    seedTime.tm_hour = 12;
    time_t seedEpoch = mktime(&seedTime);
    struct timeval tv = { seedEpoch, 0 };
    settimeofday(&tv, nullptr);

    Wire.begin(appState.config.sda_pin, appState.config.scl_pin);
    if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
        Serial.println("SSD1306 allocation failed");
        for (;;);
    }
    u8g2.begin(display);
    u8g2.setFontMode(1);
    u8g2.setForegroundColor(SSD1306_WHITE);
    setDisplayLanguage(appState.config.display_lang);

    if (appState.config.button_type == "switch") {
        button.setup(appState.config.button_pin, INPUT_PULLUP, true);
    } else {
        button.setup(appState.config.button_pin, INPUT, false);
    }
    pixelMac.seed(esp_random());
    button.attachMultiClick(handleDemoClicks);
    button.attachClick(handleSingleClick);
    button.attachDoubleClick(handleDoubleClick);
    button.attachLongPressStart(handleLongPress);
    button.setDebounceMs(50);
    button.setClickMs(150);
    button.setPressMs(500);
    button.reset();

    jumpToFirstEnabledScreen(appState);
    display.clearDisplay();
    drawCurrentScreen(appState);
    display.display();
    lastScreenSwitch = millis();
}

void loop() {
    button.tick();

    uint32_t now = millis();
    const auto& config = appState.config;
    const auto step = pixelMac.schedule(now, simulatedSignals(now), currentScreen == SCREEN_PIXEL_MAC,
                                        !config.show_pixel_mac, config.pixel_mac_reactions);
    lastScreenSwitch += step.pausedMs;
    if (config.screen_auto_cycle && step.switchDue(now, lastScreenSwitch, config.screen_interval_sec * 1000UL)) {
        pixelMac.tick(now, false);
        switchToNextScreen(appState);
        now = lastScreenSwitch = millis();
    }

    const bool due = pixelMac.tick(now, currentScreen == SCREEN_PIXEL_MAC);
    if (due || step.restore) {
        display.clearDisplay();
        drawCurrentScreen(appState);
        if (step.restore || memcmp(screenBufferNew, display.getBuffer(), sizeof screenBufferNew) != 0) {
            display.display();
            memcpy(screenBufferNew, display.getBuffer(), sizeof screenBufferNew);
        }
    }
}
