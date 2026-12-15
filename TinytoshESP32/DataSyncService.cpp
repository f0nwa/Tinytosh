#include "DataSyncService.h"

#include <Arduino.h>
#include <new>
#include <time.h>
#include <WiFi.h>

#include "AirQualityService.h"
#include "BackgroundNetwork.h"
#include "BambuService.h"
#include "CalendarService.h"
#include "ConfigManager.h"
#include "CryptoService.h"
#include "CurrencyService.h"
#include "DaylightService.h"
#include "FlightService.h"
#include "IntervalLimits.h"
#include "IssService.h"
#include "MoonService.h"
#include "PopulationService.h"
#include "StockService.h"
#include "TimeService.h"
#include "WeatherService.h"


extern ConfigManager configManager;
extern BambuService bambuService;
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

void DataSyncService::requestImmediateBackgroundSync(bool refreshLocationAndTime) {
    configGeneration.fetch_add(1);
    trackers = FetchTrackers{};
    plan.request(refreshLocationAndTime);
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
        plan.retry(millis());
        delete job;
        return;
    }

    plan.completed(millis(), state.config.show_flight, job->anyFailed);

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
    if (!plan.ready(millis())) return;
    const bool flightOnly = plan.flightOnly();
    const bool dueGlobal = plan.full() || (!flightOnly && isGlobalSyncDue(state.config, nightModeLatched));
    const bool doWeather = !flightOnly && isDue(SCREEN_WEATHER, state.config, nightModeLatched);
    const bool doAqi = !flightOnly && isDue(SCREEN_AIR_QUALITY, state.config, nightModeLatched);
    const bool doIss = !flightOnly && isDue(SCREEN_ISS, state.config, nightModeLatched);
    const bool doFlight = !plan.full() && isDue(SCREEN_FLIGHT, state.config, nightModeLatched);
    const bool doStock = !flightOnly && isDue(SCREEN_STOCK, state.config, nightModeLatched);
    const bool doCrypto = !flightOnly && isDue(SCREEN_CRYPTO, state.config, nightModeLatched);
    const bool doCurrency = !flightOnly && isDue(SCREEN_CURRENCY, state.config, nightModeLatched);

    bool anyScreenDue = dueGlobal || doWeather || doAqi || doIss || doFlight || doStock || doCrypto || doCurrency;

    // Refresh the date-dependent screens once when NTP catches up after boot.
    struct tm timeinfo;
    if (!anyScreenDue && !(dateSyncPending.load() && TimeService::tryGetLocalTime(timeinfo))) return;

    PendingBgJob* job = new (std::nothrow) PendingBgJob();
    if (!job) {
        Serial.println("Background Task: Out of memory allocating sync snapshot.");
        plan.retry(millis());
        return;
    }

    job->generation = configGeneration.load();
    job->config = state.config;
    job->nightModeLatched = nightModeLatched;
    job->dueGlobalAtStart = dueGlobal;
    job->refreshLocationAndTime = plan.refreshTime();
    job->flightOnly = flightOnly;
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
    if (!flightOnly) job->population = state.population;

    inFlightJob = job;
    isBackgroundSyncRunning.store(true);
    bambuService.pauseTlsForSync(0);

    Serial.println("Spawning background data update task...");
    if (xTaskCreate(backgroundSyncTaskTrampoline, "BgUpdateTask", 8192, this, 1, nullptr) != pdPASS) {
        Serial.println("Background Task: Could not create update task. Will retry shortly.");
        bambuService.resumeTlsAfterSync();
        delete job;
        inFlightJob = nullptr;
        plan.retry(millis());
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
        bambuService.resumeTlsAfterSync();
        isBackgroundSyncRunning.store(false);
        vTaskDelete(NULL);
        return;
    }

    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("Background Task: WiFi offline. Will retry shortly.");
        bambuService.resumeTlsAfterSync();
        job->wifiOffline = true;
        completedJob.store(job);
        isBackgroundSyncRunning.store(false);
        vTaskDelete(NULL);
        return;
    }

    // Освобождаем постоянный TLS Bambu на время фоновых HTTPS-запросов,
    // чтобы на ESP32-C3 не держать две mbedTLS-сессии в куче одновременно.
    bambuService.pauseTlsForSync(4000);

    Config& config = job->config;

    if (job->refreshLocationAndTime) {
        if (config.auto_detect) {
            BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
            if (timeService.fetchLocationData(config)) {
                job->locationUpdated = true;
            }
        }
        timeService.syncNTP(config.timezone);
    }

    struct tm timeinfo;
    const bool hasLocalDate = !job->flightOnly && TimeService::tryGetLocalTime(timeinfo);
    if (!job->flightOnly) dateSyncPending.store(!hasLocalDate);
    if (hasLocalDate) {
        int current_year = timeinfo.tm_year + 1900;
        int current_yday = timeinfo.tm_yday;
        if (config.show_daylight && job->prevDaylightYday != current_yday) {
            BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
            if (daylightService.fetchDaylight(config, job->daylight)) job->updatedDaylight = true;
        }
        if (config.show_moon && job->prevMoonYday != current_yday) {
            BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
            if (moonService.fetchMoon(config, job->moon)) job->updatedMoon = true;
        }
        if (config.show_population && job->prevPopYday != current_yday) {
            BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
            if (populationService.fetchPopulation(config, job->population)) job->updatedPopulation = true;
        }
        if (config.show_calendar && config.calendar_show_holidays && job->prevCalYear != current_year) {
            BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
            calendarService.fetchHolidays(config.country_code, job->calendar);
            if (job->calendar.last_fetch_year == current_year) job->updatedCalendar = true;
        }
    }

    if (job->doWeather) {
        BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
        if (weatherService.fetchWeather(config, job->weather, TimeService::getCurrentTime(config.time_format))) {
            job->updatedWeather = true;
        } else {
            job->anyFailed = true;
        }
    }
    if (job->doAqi) {
        BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
        if (airQualityService.fetchAirQuality(config, job->aqi)) {
            job->updatedAqi = true;
        } else {
            job->anyFailed = true;
        }
    }
    if (job->doIss) {
        BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
        if (issService.fetchIss(config, job->iss)) {
            job->updatedIss = true;
        } else {
            job->anyFailed = true;
        }
    }
    if (job->doFlight) {
        BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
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
            BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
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
            BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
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
            BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
            if (currencyService.fetchRate(config.currency_bases[i], config.currency_targets[i], job->currencies[i])) {
                job->updatedCurrency[i] = true;
            } else {
                allOk = false;
                job->anyFailed = true;
            }
        }
        job->allCurrenciesOk = allOk;
    }

    BackgroundNetwork::sampleStack(BackgroundNetwork::syncStack);
    Serial.println("Background Task: Updates complete.");
    bambuService.resumeTlsAfterSync();
    completedJob.store(job);
    isBackgroundSyncRunning.store(false);
    vTaskDelete(NULL);
}
