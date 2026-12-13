#include <cassert>
#include <cstring>
#include <iostream>
#include <string>

#include "../TinytoshESP32/DisplayI18n.h"

int main() {
    using namespace DisplayI18n;

    // 1. Language normalization
    assert(std::string(normalizeLanguage("ru")) == "ru");
    assert(std::string(normalizeLanguage("en")) == "en");
    assert(std::string(normalizeLanguage("de")) == "en");
    assert(std::string(normalizeLanguage("")) == "en");
    assert(std::string(normalizeLanguage(nullptr)) == "en");
    assert(isRussian("ru"));
    assert(!isRussian("en"));
    assert(!isRussian(nullptr));

    // 2. Months & weekdays
    for (int m = 0; m < 12; m++) {
        assert(std::strlen(monthUpper(m, false)) > 0);
        assert(std::strlen(monthUpper(m, true)) > 0);
        assert(std::strlen(monthShort(m, false)) > 0);
        assert(std::strlen(monthShort(m, true)) > 0);
    }
    assert(std::string(monthUpper(11, true)) == "ДЕКАБРЬ");
    assert(std::string(monthShort(11, true)) == "дек");

    for (int d = 0; d < 7; d++) {
        assert(std::strlen(weekdayFull(d, false)) > 0);
        assert(std::strlen(weekdayFull(d, true)) > 0);
        assert(std::strlen(calendarHeader(d, true, false)) > 0);
        assert(std::strlen(calendarHeader(d, true, true)) > 0);
        assert(std::strlen(calendarHeader(d, false, true)) > 0);
    }
    assert(std::string(calendarHeader(0, true, true)) == "П");
    assert(std::string(calendarHeader(0, false, true)) == "В");

    // 3. Weather, AQI, Moon, Media translations
    assert(std::string(weatherDescription(0, true)) == "Ясно");
    assert(std::string(weatherDescription(2, true)) == "Облачно");
    assert(std::string(weatherDescription(61, true)) == "Дождь");
    assert(std::string(weatherDescription(80, true)) == "Дождь");
    assert(std::string(weatherDescription(82, false)) == "Rain");
    assert(std::string(weatherDescription(73, true)) == "Снег");
    assert(std::string(weatherDescription(85, true)) == "Снег");
    assert(std::string(weatherDescription(86, false)) == "Snow");
    assert(std::string(weatherDescription(95, true)) == "Гроза");
    assert(std::string(weatherDescription(0, false)) == "Clear Sky");

    assert(std::string(translateAqiStatus("Good", true)) == "Хорошо");
    assert(std::string(translateAqiStatus("Moderate", true)) == "Умеренно");
    assert(std::string(translateAqiStatus("Hazardous", true)) == "Опасно");
    assert(std::string(translateAqiStatus("Good", false)) == "Good");

    assert(std::string(translateMoonPhaseUpper("New Moon", true)) == "НОВОЛУНИЕ");
    assert(std::string(translateMoonPhaseUpper("First Quarter", true)) == "ПЕРВАЯ ЧЕТВ.");
    assert(std::string(translateMoonPhaseUpper("Full Moon", true)) == "ПОЛНОЛУНИЕ");
    assert(std::string(translateMoonPhaseUpper("Waning Crescent", true)) == "СТАРЫЙ СЕРП");

    assert(std::string(translateMediaStatus("PLAYING", true)) == "ИГРАЕТ");
    assert(std::string(translateMediaStatus("PAUSED", true)) == "ПАУЗА");
    assert(std::string(translateMediaStatus("", true)) == "СТОП");

    // 4. Duration and full date formatting
    assert(formatDurationCompact(754, false) == "12h34m");
    assert(formatDurationCompact(754, true) == "12ч34м");
    assert(formatDurationCompact(-1, true) == "--");

    struct tm sample{};
    sample.tm_wday = 4;  // Thursday
    sample.tm_mday = 10;
    sample.tm_mon = 11;  // December
    assert(formatFullDate(sample, false) == "Thursday, Dec 10");
    assert(formatFullDate(sample, true) == "Четверг, 10 дек");

    std::cout << "display_i18n_test: ALL PASSED\n";
    return 0;
}
