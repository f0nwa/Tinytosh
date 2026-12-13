#ifndef DISPLAY_I18N_H
#define DISPLAY_I18N_H

#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

namespace DisplayI18n {

inline bool isRussian(const char* lang) {
    return lang != nullptr && std::strcmp(lang, "ru") == 0;
}

inline const char* normalizeLanguage(const char* lang) {
    return isRussian(lang) ? "ru" : "en";
}

enum class TextKey {
    Starting,
    ConfigLoaded,
    WifiNotConnected,
    ConnectToWifi,
    Password,
    Connecting,
    SearchingWifi,
    ConnectedToWifi,
    NamePrefix,
    Loading,
    ConnectFailed,
    UseWebPanelWifi,
    AutoCycleOn,
    AutoCycleOff,
    NoData,
    NoLocation,
    NoDate,
    NoDaylightData,
    NoMoonData,
    NoIssData,
    NoPopulaceData,
    NoCryptoData,
    NoCurrencyData,
    NoStockData,
    NoPc,
    NoMedia,
    NoPrinter,
    NoAircraft,
    World,
    IssTracker,
    AltKm,
    AltMi,
    SpdKmh,
    SpdMph,
    DistKm,
    DistMi,
    Lat,
    Lon,
    Idle,
    MediaPlaying,
    MediaPaused,
    MediaStopped,
    Unknown,
    UnitKm,
    UnitHpa,
    UnitM,
    UnitFt,
    UnitKmh,
    UnitKt,
    UnitNm,
    UnitMinShort,
    UnitHourShort
};

inline const char* text(TextKey key, bool ru) {
    switch (key) {
        case TextKey::Starting:         return ru ? "Запуск..." : "Starting...";
        case TextKey::ConfigLoaded:     return ru ? "Настройки загружены" : "Config Loaded!";
        case TextKey::WifiNotConnected: return ru ? "Нет подключения Wi-Fi" : "WiFi not connected";
        case TextKey::ConnectToWifi:    return ru ? "Подключитесь к Wi-Fi:" : "Connect to WiFi:";
        case TextKey::Password:         return ru ? "Пароль:" : "Password:";
        case TextKey::Connecting:       return ru ? "Подключение..." : "Connecting...";
        case TextKey::SearchingWifi:    return ru ? "Поиск сети Wi-Fi..." : "Searching WiFi...";
        case TextKey::ConnectedToWifi:  return ru ? "Wi-Fi подключён!" : "Connected to WiFi!";
        case TextKey::NamePrefix:       return ru ? "Имя: " : "Name: ";
        case TextKey::Loading:          return ru ? "Загрузка..." : "Loading...";
        case TextKey::ConnectFailed:    return ru ? "Ошибка подключения" : "Connect Failed!";
        case TextKey::UseWebPanelWifi:  return ru ? "Настройте Wi-Fi в панели" : "Use Web Panel to set WiFi.";
        case TextKey::AutoCycleOn:      return ru ? "Автоцикл вкл." : "Auto Cycle On";
        case TextKey::AutoCycleOff:     return ru ? "Автоцикл выкл." : "Auto Cycle Off";
        case TextKey::NoData:           return ru ? "Нет данных" : "No Data";
        case TextKey::NoLocation:       return ru ? "Нет локации" : "No Location";
        case TextKey::NoDate:           return ru ? "Нет даты" : "No Date";
        case TextKey::NoDaylightData:   return ru ? "Нет данных дня" : "No Daylight Data";
        case TextKey::NoMoonData:       return ru ? "Нет данных Луны" : "No Moon Data";
        case TextKey::NoIssData:        return ru ? "Нет данных МКС" : "No ISS Data";
        case TextKey::NoPopulaceData:   return ru ? "Нет данных" : "No Populace Data";
        case TextKey::NoCryptoData:     return ru ? "Нет данных крипто" : "No Crypto Data";
        case TextKey::NoCurrencyData:   return ru ? "Нет данных валют" : "No Currency Data";
        case TextKey::NoStockData:      return ru ? "Нет данных акций" : "No Stock Data";
        case TextKey::NoPc:             return ru ? "Нет ПК" : "No PC";
        case TextKey::NoMedia:          return ru ? "Нет медиа" : "No Media";
        case TextKey::NoPrinter:        return ru ? "Нет принтера" : "No Printer";
        case TextKey::NoAircraft:       return ru ? "Нет самолётов" : "No Aircraft";
        case TextKey::World:            return ru ? "Мир" : "World";
        case TextKey::IssTracker:       return ru ? "ТРЕКЕР МКС" : "ISS TRACKER";
        case TextKey::AltKm:            return ru ? "ВЫС КМ" : "ALT KM";
        case TextKey::AltMi:            return ru ? "ВЫС МИ" : "ALT MI";
        case TextKey::SpdKmh:           return ru ? "СКР КМ/Ч" : "SPD KM/H";
        case TextKey::SpdMph:           return ru ? "СКР МИ/Ч" : "SPD MPH";
        case TextKey::DistKm:           return ru ? "ДИСТ КМ" : "DIST KM";
        case TextKey::DistMi:           return ru ? "ДИСТ МИ" : "DIST MI";
        case TextKey::Lat:              return ru ? "ШИР" : "LAT";
        case TextKey::Lon:              return ru ? "ДОЛ" : "LON";
        case TextKey::Idle:             return ru ? "ОЖИД." : "IDLE";
        case TextKey::MediaPlaying:     return ru ? "ИГРАЕТ" : "PLAYING";
        case TextKey::MediaPaused:      return ru ? "ПАУЗА" : "PAUSED";
        case TextKey::MediaStopped:     return ru ? "СТОП" : "STOPPED";
        case TextKey::Unknown:          return ru ? "Неизвестно" : "Unknown";
        case TextKey::UnitKm:           return ru ? "км" : "km";
        case TextKey::UnitHpa:          return ru ? "гПа" : "hPa";
        case TextKey::UnitM:            return ru ? "м" : "m";
        case TextKey::UnitFt:           return ru ? "фт" : "ft";
        case TextKey::UnitKmh:          return ru ? "км/ч" : "km/h";
        case TextKey::UnitKt:           return ru ? "уз" : "kt";
        case TextKey::UnitNm:           return ru ? "м.м" : "nm";
        case TextKey::UnitMinShort:     return ru ? "м" : "m";
        case TextKey::UnitHourShort:    return ru ? "ч" : "h";
    }
    return "";
}

inline const char* monthUpper(int mon, bool ru) {
    static const char* const kEn[12] = {
        "JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE",
        "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"
    };
    static const char* const kRu[12] = {
        "ЯНВАРЬ", "ФЕВРАЛЬ", "МАРТ", "АПРЕЛЬ", "МАЙ", "ИЮНЬ",
        "ИЮЛЬ", "АВГУСТ", "СЕНТЯБРЬ", "ОКТЯБРЬ", "НОЯБРЬ", "ДЕКАБРЬ"
    };
    if (mon < 0 || mon > 11) return "";
    return ru ? kRu[mon] : kEn[mon];
}

inline const char* monthShort(int mon, bool ru) {
    static const char* const kEn[12] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    static const char* const kRu[12] = {
        "янв", "фев", "мар", "апр", "май", "июн",
        "июл", "авг", "сен", "окт", "ноя", "дек"
    };
    if (mon < 0 || mon > 11) return "";
    return ru ? kRu[mon] : kEn[mon];
}

inline const char* weekdayFull(int wday, bool ru) {
    static const char* const kEn[7] = {
        "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
    };
    // Compact Russian names to fit 57px left column in Calendar screen
    static const char* const kRu[7] = {
        "Воскр.", "Понед.", "Вторник", "Среда", "Четверг", "Пятница", "Суббота"
    };
    if (wday < 0 || wday > 6) return "";
    return ru ? kRu[wday] : kEn[wday];
}

inline const char* weekdayTimeScreen(int wday, bool ru) {
    static const char* const kEn[7] = {
        "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"
    };
    static const char* const kRu[7] = {
        "Воскресенье", "Понедельник", "Вторник", "Среда", "Четверг", "Пятница", "Суббота"
    };
    if (wday < 0 || wday > 6) return "";
    return ru ? kRu[wday] : kEn[wday];
}

inline const char* calendarHeader(int col, bool mondayFirst, bool ru) {
    static const char* const kEnMon[7] = {"M", "T", "W", "T", "F", "S", "S"};
    static const char* const kEnSun[7] = {"S", "M", "T", "W", "T", "F", "S"};
    static const char* const kRuMon[7] = {"П", "В", "С", "Ч", "П", "С", "В"};
    static const char* const kRuSun[7] = {"В", "П", "В", "С", "Ч", "П", "С"};
    if (col < 0 || col > 6) return "";
    if (ru) return mondayFirst ? kRuMon[col] : kRuSun[col];
    return mondayFirst ? kEnMon[col] : kEnSun[col];
}

inline const char* weatherDescription(int wmoCode, bool ru) {
    if (wmoCode == 0) return ru ? "Ясно" : "Clear Sky";
    if (wmoCode >= 1 && wmoCode <= 3) return ru ? "Облачно" : "Cloudy";
    if (wmoCode >= 45 && wmoCode <= 48) return ru ? "Туман" : "Fog";
    if ((wmoCode >= 51 && wmoCode <= 67) || (wmoCode >= 80 && wmoCode <= 82)) return ru ? "Дождь" : "Rain";
    if ((wmoCode >= 71 && wmoCode <= 77) || (wmoCode >= 85 && wmoCode <= 86)) return ru ? "Снег" : "Snow";
    if (wmoCode >= 95) return ru ? "Гроза" : "Thunder";
    return ru ? "Неизвестно" : "Unknown";
}

inline const char* translateAqiStatus(const char* enStatus, bool ru) {
    if (!ru || enStatus == nullptr) return enStatus ? enStatus : "";
    if (std::strcmp(enStatus, "Good") == 0) return "Хорошо";
    if (std::strcmp(enStatus, "Fair") == 0) return "Норма";
    if (std::strcmp(enStatus, "Moderate") == 0) return "Умеренно";
    if (std::strcmp(enStatus, "Poor") == 0) return "Плохо";
    if (std::strcmp(enStatus, "Very Poor") == 0) return "Оч. плохо";
    if (std::strcmp(enStatus, "Extreme") == 0) return "Опасно";
    if (std::strcmp(enStatus, "Sensitive") == 0) return "Умеренно";
    if (std::strcmp(enStatus, "Unhealthy") == 0) return "Вредно";
    if (std::strcmp(enStatus, "V. Unhealthy") == 0) return "Оч. вредно";
    if (std::strcmp(enStatus, "Hazardous") == 0) return "Опасно";
    return enStatus;
}

inline const char* translateMoonPhaseUpper(const char* enPhase, bool ru) {
    if (enPhase == nullptr) return "";
    if (!ru) return enPhase;
    if (std::strstr(enPhase, "New") != nullptr) return "НОВОЛУНИЕ";
    if (std::strstr(enPhase, "Waxing Crescent") != nullptr) return "РАСТУЩИЙ СЕРП";
    if (std::strstr(enPhase, "First Quarter") != nullptr) return "ПЕРВАЯ ЧЕТВ.";
    if (std::strstr(enPhase, "Waxing Gibbous") != nullptr) return "РАСТУЩАЯ ЛУНА";
    if (std::strstr(enPhase, "Full") != nullptr) return "ПОЛНОЛУНИЕ";
    if (std::strstr(enPhase, "Waning Gibbous") != nullptr) return "УБЫВАЮЩАЯ ЛУНА";
    if (std::strstr(enPhase, "Last Quarter") != nullptr || std::strstr(enPhase, "Third Quarter") != nullptr) return "ПОСЛ. ЧЕТВ.";
    if (std::strstr(enPhase, "Waning Crescent") != nullptr) return "СТАРЫЙ СЕРП";
    return enPhase;
}

inline const char* translateMediaStatus(const char* rawStatus, bool ru) {
    if (rawStatus == nullptr || rawStatus[0] == '\0') {
        return text(TextKey::MediaStopped, ru);
    }
    if (std::strcmp(rawStatus, "PLAYING") == 0 || std::strcmp(rawStatus, "Playing") == 0 || std::strcmp(rawStatus, "playing") == 0) {
        return text(TextKey::MediaPlaying, ru);
    }
    if (std::strcmp(rawStatus, "PAUSED") == 0 || std::strcmp(rawStatus, "Paused") == 0 || std::strcmp(rawStatus, "paused") == 0) {
        return text(TextKey::MediaPaused, ru);
    }
    if (std::strcmp(rawStatus, "STOPPED") == 0 || std::strcmp(rawStatus, "Stopped") == 0 || std::strcmp(rawStatus, "stopped") == 0) {
        return text(TextKey::MediaStopped, ru);
    }
    return rawStatus;
}

inline std::string formatDurationCompact(int mins, bool ru) {
    if (mins < 0) return "--";
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%d%s%d%s",
                  mins / 60, text(TextKey::UnitHourShort, ru),
                  mins % 60, text(TextKey::UnitMinShort, ru));
    return std::string(buf);
}

inline std::string formatFullDate(const struct tm& timeinfo, bool ru) {
    char buf[64];
    if (ru) {
        std::snprintf(buf, sizeof(buf), "%s, %d %s",
                      weekdayTimeScreen(timeinfo.tm_wday, true),
                      timeinfo.tm_mday,
                      monthShort(timeinfo.tm_mon, true));
    } else {
        std::snprintf(buf, sizeof(buf), "%s, %s %02d",
                      weekdayTimeScreen(timeinfo.tm_wday, false),
                      monthShort(timeinfo.tm_mon, false),
                      timeinfo.tm_mday);
    }
    return std::string(buf);
}

}  // namespace DisplayI18n

#endif
