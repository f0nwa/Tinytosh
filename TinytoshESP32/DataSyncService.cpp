#include "DataSyncService.h"

#include <Arduino.h>
#include <new>
#include <time.h>
#include <WiFi.h>

#include "AirQualityService.h"
#include "CalendarService.h"
#include "ConfigManager.h"
#include "CryptoService.h"
#include "CurrencyService.h"
#include "DaylightService.h"
#include "DisplayI18n.h"
#include "DisplayService.h"
#include "FlightService.h"
#include "IntervalLimits.h"
#include "IssService.h"
#include "MoonService.h"
#include "PopulationService.h"
#include "StockService.h"
#include "TimeService.h"
#include "WeatherService.h"


extern ConfigManager configManager;
extern DisplayService displayService;
extern TimeService timeService;
extern CalendarService calendarService;
extern WeatherService weatherService;
extern AirQualityService airQualityService;
extern DaylightService daylightService;
extern MoonService moonService;
extern IssService issService;
extern FlightService flightService;
extern PopulationService populationService;
extern StockService stockService;
extern CryptoService cryptoService;
extern CurrencyService currencyService;

unsigned long DataSyncService::getGlobalIntervalMs(const Config& config, bool nightModeLatched) const {
    unsigned long multiplier = nightModeLatched ? NIGHT_INTERVAL_MULTIPLIER : 1;
    return IntervalLimits::syncIntervalToMs(config.refresh_interval_min, multiplier);
}

bool DataSyncService::isFetchDue(unsigned long lastFetch, int customMin, const Config& config, bool nightModeLatched) const {
    if (lastFetch == 0) {
        return true;
    }
    int effectiveCustomMin = IntervalLimits::clampCustomSyncMinutes(customMin);
    if (effectiveCustomMin <= 0) {
        return isGlobalSyncDue(config, nightModeLatched);
    }

    unsigned long multiplier = nightModeLatched ? NIGHT_INTERVAL_MULTIPLIER : 1;
    unsigned long intervalMs = IntervalLimits::syncIntervalToMs(static_cast<unsigned long>(effectiveCustomMin), multiplier);
    return (millis() - lastFetch) > intervalMs;
}

bool DataSyncService::isGlobalSyncDue(const Config& config, bool nightModeLatched) const {
    return (millis() - trackers.lastDataUpdate) > getGlobalIntervalMs(config, nightModeLatched);
}

void DataSyncService::markGlobalSynced() {
    trackers.lastDataUpdate = millis();
}

bool DataSyncService::isDue(ScreenType screen, const Config& config, bool nightModeLatched) const {
    switch (screen) {
        case SCREEN_WEATHER:
            return config.show_weather && isFetchDue(trackers.lastWeatherFetch, config.custom_weather_int_min, config, nightModeLatched);
        case SCREEN_AIR_QUALITY:
            return config.show_aqi && isFetchDue(trackers.lastAqiFetch, config.custom_aqi_int_min, config, nightModeLatched);
        case SCREEN_ISS:
            return config.show_iss && isFetchDue(trackers.lastIssFetch, config.custom_iss_int_min, config, nightModeLatched);
        case SCREEN_FLIGHT:
            return config.show_flight && isFetchDue(trackers.lastFlightFetch, config.custom_flight_int_min, config, nightModeLatched);
        case SCREEN_STOCK:
            return config.show_stock && isFetchDue(trackers.lastStockFetch, config.custom_stock_int_min, config, nightModeLatched);
        case SCREEN_CRYPTO:
            return config.show_crypto && isFetchDue(trackers.lastCryptoFetch, config.custom_crypto_int_min, config, nightModeLatched);
        case SCREEN_CURRENCY:
            return config.show_currency && isFetchDue(trackers.lastCurrencyFetch, config.custom_currency_int_min, config, nightModeLatched);
        default:
            return false;
    }
}

void DataSyncService::markFetched(ScreenType screen) {
    unsigned long now = millis();
    switch (screen) {
        case SCREEN_WEATHER: trackers.lastWeatherFetch = now; break;
        case SCREEN_AIR_QUALITY: trackers.lastAqiFetch = now; break;
        case SCREEN_ISS: trackers.lastIssFetch = now; break;
        case SCREEN_FLIGHT: trackers.lastFlightFetch = now; break;
        case SCREEN_STOCK: trackers.lastStockFetch = now; break;
        case SCREEN_CRYPTO: trackers.lastCryptoFetch = now; break;
        case SCREEN_CURRENCY: trackers.lastCurrencyFetch = now; break;
        default: break;
    }
}

void DataSyncService::runFullSync(AppState& state) {
    Config& config = state.config;
    bool ru = DisplayI18n::isRussian(config.display_lang.c_str());

    // 1. Location Detection
    if (config.auto_detect) {
        displayService.showOLEDStatus({"\n", "\n", ru ? "Определение локации..." : "Detecting Location...", "\n", ru ? "Подождите..." : "Please wait..."}, true);
        if (timeService.fetchLocationData(config)) {
            Serial.println("Location updated via IP");
        }
    }

    // 2. Sync Time (Depends on Location/Timezone)
    displayService.showOLEDStatus({"\n", "\n", ru ? "Синхр. времени..." : "Syncing Time...", "\n", ru ? "Пояс:" : "Timezone:", config.timezone}, true);
    timeService.syncNTP(config.timezone);

    struct tm timeinfo = {};
    const bool hasLocalDate = TimeService::tryGetLocalTime(timeinfo);
    dateSyncPending = !hasLocalDate;
    int current_year = timeinfo.tm_year + 1900;
    int current_yday = timeinfo.tm_yday;

    // 3. Fetch Calendar (Holidays - Depends on Country (Country Code))
    if (hasLocalDate && config.show_calendar && config.calendar_show_holidays && state.calendar.last_fetch_year != current_year) {
        displayService.showOLEDStatus({"\n", "\n", ru ? "Календарь..." : "Updating Calendar...", "\n", ru ? "Страна:" : "Country:", config.country}, true);
        calendarService.fetchHolidays(config.country_code, state.calendar);
    }

    // 4. Fetch Weather (Depends on Lat/Lon)
    if (config.show_weather) {
        displayService.showOLEDStatus({"\n", "\n", ru ? "Погода..." : "Updating Weather...", "\n", ru ? "Город:" : "Location:", config.city}, true);
        String updateTime = TimeService::getCurrentTime(config.time_format);
        if (weatherService.fetchWeather(config, state.weather, updateTime)) {
            state.weather.last_success_ms = millis();
        }
        markFetched(SCREEN_WEATHER);
    }

    // 5. Fetch Air Quality (Depends on Lat/Lon)
    if (config.show_aqi) {
        displayService.showOLEDStatus({"\n", "\n", ru ? "Качество воздуха..." : "Updating AQI...", "\n", ru ? "Город:" : "Location:", config.city}, true);
        if (airQualityService.fetchAirQuality(config, state.aqi)) {
            state.aqi.last_success_ms = millis();
        }
        markFetched(SCREEN_AIR_QUALITY);
    }

    // 6. Fetch Daylight (Depends on Lat/Lon)
    if (hasLocalDate && config.show_daylight && state.daylight.last_fetch_yday != current_yday) {
        displayService.showOLEDStatus({"\n", "\n", ru ? "Световой день..." : "Updating Daylight...", "\n", ru ? "Город:" : "Location:", config.city}, true);
        daylightService.fetchDaylight(config, state.daylight);
    }

    // 7. Fetch Moon (Depends on Lat/Lon)
    if (hasLocalDate && config.show_moon && state.moon.last_fetch_yday != current_yday) {
        displayService.showOLEDStatus({"\n", "\n", ru ? "Фаза Луны..." : "Updating Moon...", "\n", ru ? "Город:" : "Location:", config.city}, true);
        moonService.fetchMoon(config, state.moon);
    }

    // 8. Fetch ISS (Independent)
    if (config.show_iss) {
        displayService.showOLEDStatus({"\n", "\n", ru ? "Трекер МКС..." : "Updating ISS...", "\n", ru ? "Объект:" : "Tracking:", ru ? "МКС" : "Space Station"}, true);
        issService.fetchIss(config, state.iss, true);
        markFetched(SCREEN_ISS);
    }

    // 9. Fetch Flight Radar (Depends on Lat/Lon)
    if (config.show_flight) {
        displayService.showOLEDStatus({"\n", "\n", ru ? "Радар полётов..." : "Updating Flights...", "\n", ru ? "Радиус:" : "Radius:", String(config.flight_radius_nm) + (ru ? " м.м" : " nm")}, true);
        if (flightService.fetchFlights(config, state.flight)) {
            state.flight.last_success_ms = millis();
        }
        markFetched(SCREEN_FLIGHT);
    }

    // 10. Fetch Population (Depends on Country Code)
    if (hasLocalDate && config.show_population && state.population.last_fetch_yday != current_yday) {
        String popLoc = (config.pop_show_world && config.pop_show_country && config.country_code != "") ? ((ru ? "Мир + " : "World + ") + config.country_code) : (config.pop_show_world ? (ru ? "Мир" : "World") : config.country_code);
        displayService.showOLEDStatus({"\n", "\n", ru ? "Население..." : "Updating Populace...", "\n", ru ? "Регион:" : "Location:", popLoc}, true);
        populationService.fetchPopulation(config, state.population);
    }

    // 11. Fetch Stocks (Independent)
    if (config.show_stock) {
        for (int i = 0; i < config.stock_count; i++) {
            displayService.showOLEDStatus({"\n", "\n", ru ? "Акции..." : "Updating Stocks...", "\n", ru ? "Тикер:" : "Stock:", config.stock_symbols[i]}, true);
            stockService.fetchStock(config.stock_symbols[i], state.stocks[i]);
        }
        markFetched(SCREEN_STOCK);
    }

    // 12. Fetch Crypto (Independent)
    if (config.show_crypto) {
        for (int i = 0; i < config.crypto_count; i++) {
            displayService.showOLEDStatus({"\n", "\n", ru ? "Криптовалюты..." : "Updating Crypto...", "\n", ru ? "Монета ID:" : "Ticker ID:", String(config.crypto_ids[i])}, true);
            cryptoService.fetchPrice(config.crypto_ids[i], state.cryptos[i]);
        }
        markFetched(SCREEN_CRYPTO);
    }

    // 13. Fetch Currency (Independent)
    if (config.show_currency) {
        for (int i = 0; i < config.currency_count; i++) {
            String baseUpper = String(config.currency_bases[i]);
            baseUpper.toUpperCase();
            String targetUpper = String(config.currency_targets[i]);
            targetUpper.toUpperCase();

            displayService.showOLEDStatus({"\n", "\n", ru ? "Курсы валют..." : "Updating Currency...", "\n", ru ? "Пара:" : "Currencies:", baseUpper + " -> " + targetUpper}, true);
            currencyService.fetchRate(config.currency_bases[i], config.currency_targets[i], state.currencies[i]);
        }
        markFetched(SCREEN_CURRENCY);
    }

    displayService.showOLEDStatus({"\n", "\n", ru ? "Данные обновлены" : "Data Updated", "\n", "\n", ru ? "Tinytosh готов" : "Tinytosh is Ready", "\n", "\n", ru ? "Добро пожаловать!" : "Welcome!"}, true);

    // 14. Save Everything
    configManager.saveConfig(config);

    markGlobalSynced();
}

void DataSyncService::requestImmediateBackgroundSync(bool refreshLocationAndTime) {
    configGeneration.fetch_add(1);
    trackers = FetchTrackers{};
    lastFailedAttempt.reset();
    if (refreshLocationAndTime) {
        immediateLocationTimeRefresh.store(true);
    }
    immediateSyncPending.store(true);
}

void DataSyncService::bumpConfigGeneration() {
    configGeneration.fetch_add(1);
}

void DataSyncService::setOtaActive(bool active) {
    otaActive.store(active);
}

bool DataSyncService::isSyncRunning() const {
    return isBackgroundSyncRunning.load();
}

void DataSyncService::applyPendingBackgroundResult(AppState& state) {
    PendingBgJob* job = completedJob.exchange(nullptr);
    if (!job) return;

    if (job->generation != configGeneration.load()) {
        Serial.println("Background Task: Discarding stale result after config change.");
        delete job;
        return;
    }

    if (job->wifiOffline) {
        lastFailedAttempt = millis();
        delete job;
        return;
    }

    if (job->anyFailed) {
        lastFailedAttempt = millis();
    } else {
        lastFailedAttempt.reset();
    }

    if (job->locationUpdated) {
        bool changed = (state.config.city != job->config.city) ||
                       (state.config.country != job->config.country) ||
                       (state.config.country_code != job->config.country_code) ||
                       (state.config.timezone != job->config.timezone) ||
                       (fabs(state.config.latitude - job->config.latitude) > 0.0001f) ||
                       (fabs(state.config.longitude - job->config.longitude) > 0.0001f);
        if (changed) {
            state.config.city = job->config.city;
            state.config.country = job->config.country;
            state.config.country_code = job->config.country_code;
            state.config.latitude = job->config.latitude;
            state.config.longitude = job->config.longitude;
            state.config.timezone = job->config.timezone;
            configManager.saveConfig(state.config);
        }
    }

    if (job->updatedDaylight) state.daylight = job->daylight;
    if (job->updatedMoon) state.moon = job->moon;
    if (job->updatedPopulation) state.population = job->population;
    if (job->updatedCalendar) state.calendar = job->calendar;
    if (job->updatedWeather) {
        state.weather = job->weather;
        state.weather.last_success_ms = millis();
        markFetched(SCREEN_WEATHER);
    }
    if (job->updatedAqi) {
        state.aqi = job->aqi;
        state.aqi.last_success_ms = millis();
        markFetched(SCREEN_AIR_QUALITY);
    }
    if (job->updatedIss) {
        state.iss = job->iss;
        markFetched(SCREEN_ISS);
    }
    if (job->updatedFlight) {
        state.flight = job->flight;
        state.flight.last_success_ms = millis();
        markFetched(SCREEN_FLIGHT);
    }
    if (job->doStock) {
        int count = min(state.config.stock_count, MAX_MULTI_ENTRIES);
        for (int i = 0; i < count; i++) {
            if (job->updatedStock[i]) state.stocks[i] = job->stocks[i];
        }
        if (job->allStocksOk) markFetched(SCREEN_STOCK);
    }
    if (job->doCrypto) {
        int count = min(state.config.crypto_count, MAX_MULTI_ENTRIES);
        for (int i = 0; i < count; i++) {
            if (job->updatedCrypto[i]) state.cryptos[i] = job->cryptos[i];
        }
        if (job->allCryptosOk) markFetched(SCREEN_CRYPTO);
    }
    if (job->doCurrency) {
        int count = min(state.config.currency_count, MAX_MULTI_ENTRIES);
        for (int i = 0; i < count; i++) {
            if (job->updatedCurrency[i]) state.currencies[i] = job->currencies[i];
        }
        if (job->allCurrenciesOk) markFetched(SCREEN_CURRENCY);
    }
    if (job->dueGlobalAtStart) {
        markGlobalSynced();
    }

    delete job;
}

void DataSyncService::maybeStartBackgroundSync(AppState& state, bool nightModeLatched) {
    if (isBackgroundSyncRunning.load() || otaActive.load()) return;
    if (completedJob.load() != nullptr) return;
    const bool forceNow = immediateSyncPending.load();
    if (!forceNow && lastFailedAttempt && (millis() - *lastFailedAttempt) < RETRY_BACKOFF_MS) return;

    const bool dueGlobal = forceNow || isGlobalSyncDue(state.config, nightModeLatched);
    const bool doWeather = isDue(SCREEN_WEATHER, state.config, nightModeLatched);
    const bool doAqi = isDue(SCREEN_AIR_QUALITY, state.config, nightModeLatched);
    const bool doIss = isDue(SCREEN_ISS, state.config, nightModeLatched);
    const bool doFlight = isDue(SCREEN_FLIGHT, state.config, nightModeLatched);
    const bool doStock = isDue(SCREEN_STOCK, state.config, nightModeLatched);
    const bool doCrypto = isDue(SCREEN_CRYPTO, state.config, nightModeLatched);
    const bool doCurrency = isDue(SCREEN_CURRENCY, state.config, nightModeLatched);

    bool anyScreenDue = dueGlobal || doWeather || doAqi || doIss || doFlight || doStock || doCrypto || doCurrency;

    // Refresh the date-dependent screens once when NTP catches up after boot.
    struct tm timeinfo;
    if (!anyScreenDue && !(dateSyncPending.load() && TimeService::tryGetLocalTime(timeinfo))) return;

    PendingBgJob* job = new (std::nothrow) PendingBgJob();
    if (!job) {
        Serial.println("Background Task: Out of memory allocating sync snapshot.");
        lastFailedAttempt = millis();
        return;
    }

    immediateSyncPending.store(false);
    job->generation = configGeneration.load();
    job->config = state.config;
    job->nightModeLatched = nightModeLatched;
    job->dueGlobalAtStart = dueGlobal;
    job->refreshLocationAndTime = immediateLocationTimeRefresh.exchange(false);
    job->prevDaylightYday = state.daylight.last_fetch_yday;
    job->prevMoonYday = state.moon.last_fetch_yday;
    job->prevPopYday = state.population.last_fetch_yday;
    job->prevCalYear = state.calendar.last_fetch_year;
    job->doWeather = doWeather;
    job->doAqi = doAqi;
    job->doIss = doIss;
    job->doFlight = doFlight;
    job->doStock = doStock;
    job->doCrypto = doCrypto;
    job->doCurrency = doCurrency;

    // Preserve previous state for incremental fields (ISS direction, Flight ADSBDB cache, Population partial)
    if (doIss) job->iss = state.iss;
    if (doFlight) job->flight = state.flight;
    job->population = state.population;

    inFlightJob = job;
    isBackgroundSyncRunning.store(true);

    Serial.println("Spawning background data update task...");
    if (xTaskCreate(backgroundSyncTaskTrampoline, "BgUpdateTask", 8192, this, 1, nullptr) != pdPASS) {
        Serial.println("Background Task: Could not create update task. Will retry shortly.");
        delete job;
        inFlightJob = nullptr;
        lastFailedAttempt = millis();
        isBackgroundSyncRunning.store(false);
    }
}

void DataSyncService::backgroundSyncTaskTrampoline(void* parameter) {
    static_cast<DataSyncService*>(parameter)->runBackgroundSyncBody();
}

void DataSyncService::runBackgroundSyncBody() {
    Serial.println("Background Task: Starting API updates...");
    PendingBgJob* job = inFlightJob;
    inFlightJob = nullptr;

    if (!job) {
        isBackgroundSyncRunning.store(false);
        vTaskDelete(NULL);
        return;
    }

    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("Background Task: WiFi offline. Will retry shortly.");
        job->wifiOffline = true;
        completedJob.store(job);
        isBackgroundSyncRunning.store(false);
        vTaskDelete(NULL);
        return;
    }

    Config& config = job->config;

    if (job->refreshLocationAndTime) {
        if (config.auto_detect) {
            if (timeService.fetchLocationData(config)) {
                job->locationUpdated = true;
            }
        }
        timeService.syncNTP(config.timezone);
    }

    struct tm timeinfo;
    const bool hasLocalDate = TimeService::tryGetLocalTime(timeinfo);
    dateSyncPending.store(!hasLocalDate);
    if (hasLocalDate) {
        int current_year = timeinfo.tm_year + 1900;
        int current_yday = timeinfo.tm_yday;
        if (config.show_daylight && job->prevDaylightYday != current_yday) {
            if (daylightService.fetchDaylight(config, job->daylight)) job->updatedDaylight = true;
        }
        if (config.show_moon && job->prevMoonYday != current_yday) {
            if (moonService.fetchMoon(config, job->moon)) job->updatedMoon = true;
        }
        if (config.show_population && job->prevPopYday != current_yday) {
            if (populationService.fetchPopulation(config, job->population)) job->updatedPopulation = true;
        }
        if (config.show_calendar && config.calendar_show_holidays && job->prevCalYear != current_year) {
            calendarService.fetchHolidays(config.country_code, job->calendar);
            if (job->calendar.last_fetch_year == current_year) job->updatedCalendar = true;
        }
    }

    if (job->doWeather) {
        if (weatherService.fetchWeather(config, job->weather, TimeService::getCurrentTime(config.time_format))) {
            job->updatedWeather = true;
        } else {
            job->anyFailed = true;
        }
    }
    if (job->doAqi) {
        if (airQualityService.fetchAirQuality(config, job->aqi)) {
            job->updatedAqi = true;
        } else {
            job->anyFailed = true;
        }
    }
    if (job->doIss) {
        if (issService.fetchIss(config, job->iss)) {
            job->updatedIss = true;
        } else {
            job->anyFailed = true;
        }
    }
    if (job->doFlight) {
        if (flightService.fetchFlights(config, job->flight)) {
            job->updatedFlight = true;
        } else {
            job->anyFailed = true;
        }
    }
    if (job->doStock) {
        int count = min(config.stock_count, MAX_MULTI_ENTRIES);
        bool allOk = true;
        for (int i = 0; i < count; i++) {
            if (stockService.fetchStock(config.stock_symbols[i], job->stocks[i])) {
                job->updatedStock[i] = true;
            } else {
                allOk = false;
                job->anyFailed = true;
            }
        }
        job->allStocksOk = allOk;
    }
    if (job->doCrypto) {
        int count = min(config.crypto_count, MAX_MULTI_ENTRIES);
        bool allOk = true;
        for (int i = 0; i < count; i++) {
            if (cryptoService.fetchPrice(config.crypto_ids[i], job->cryptos[i])) {
                job->updatedCrypto[i] = true;
            } else {
                allOk = false;
                job->anyFailed = true;
            }
        }
        job->allCryptosOk = allOk;
    }
    if (job->doCurrency) {
        int count = min(config.currency_count, MAX_MULTI_ENTRIES);
        bool allOk = true;
        for (int i = 0; i < count; i++) {
            if (currencyService.fetchRate(config.currency_bases[i], config.currency_targets[i], job->currencies[i])) {
                job->updatedCurrency[i] = true;
            } else {
                allOk = false;
                job->anyFailed = true;
            }
        }
        job->allCurrenciesOk = allOk;
    }

    Serial.println("Background Task: Updates complete.");
    completedJob.store(job);
    isBackgroundSyncRunning.store(false);
    vTaskDelete(NULL);
}
