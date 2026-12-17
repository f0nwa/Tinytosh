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
#include "HttpFetch.h"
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

uint32_t DataSyncService::getEffectiveIntervalMs(int customMin, const Config& config, bool nightModeLatched) const {
    const unsigned long multiplier = nightModeLatched ? NIGHT_INTERVAL_MULTIPLIER : 1;
    const int effectiveCustomMin = IntervalLimits::clampCustomSyncMinutes(customMin);
    const unsigned long minutes = (effectiveCustomMin > 0)
        ? static_cast<unsigned long>(effectiveCustomMin)
        : config.refresh_interval_min;
    return static_cast<uint32_t>(IntervalLimits::syncIntervalToMs(minutes, multiplier));
}

void DataSyncService::resetAllSlots() {
    locationSlot.reset();
    weatherSlot.reset();
    aqiSlot.reset();
    issSlot.reset();
    flightSlot.reset();
    daylightSlot.reset();
    moonSlot.reset();
    populationSlot.reset();
    calendarSlot.reset();
    for (int i = 0; i < MAX_MULTI_ENTRIES; i++) {
        stockSlots[i].reset();
        cryptoSlots[i].reset();
        currencySlots[i].reset();
    }
}

namespace {
SyncStatusEntry snapshotSlot(const ServiceRetry::Slot& slot, uint32_t normalIntervalMs,
                             bool nightModeLatched, bool keepsLastData = true) {
    SyncStatusEntry entry;
    entry.state = static_cast<uint8_t>(slot.badgeState(keepsLastData));
    entry.failures = slot.consecutiveFailures;
    entry.last_http_code = slot.lastHttpCode;
    entry.last_success_ms = slot.lastSuccessMs;
    entry.next_retry_ms = slot.nextRetryMs(normalIntervalMs, nightModeLatched);
    return entry;
}

SyncStatusEntry snapshotMultiSlots(const ServiceRetry::Slot* slots, int count,
                                   uint32_t normalIntervalMs, bool nightModeLatched) {
    SyncStatusEntry entry;
    if (count <= 0) return entry;
    bool anyAttempted = false;
    bool anyFailing = false;
    uint8_t worstState = 0;
    uint8_t maxFailures = 0;
    int16_t errCode = 0;
    uint32_t latestSuccess = 0;
    uint32_t earliestRetry = 0;

    for (int i = 0; i < count; i++) {
        const auto& s = slots[i];
        if (!s.attempted) continue;
        anyAttempted = true;
        if (s.lastSuccessMs > latestSuccess) latestSuccess = s.lastSuccessMs;
        if (s.consecutiveFailures > 0) {
            anyFailing = true;
            const uint8_t st = static_cast<uint8_t>(s.badgeState(true));
            if (st > worstState) worstState = st;
            if (s.consecutiveFailures >= maxFailures) {
                maxFailures = s.consecutiveFailures;
                if (s.lastHttpCode != 0) errCode = s.lastHttpCode;
            }
            const uint32_t nextMs = s.nextRetryMs(normalIntervalMs, nightModeLatched);
            if (earliestRetry == 0 || nextMs < earliestRetry) earliestRetry = nextMs;
        }
    }
    if (!anyAttempted) return entry;
    if (!anyFailing) {
        entry.state = static_cast<uint8_t>(ServiceRetry::BadgeState::Ok);
        entry.last_success_ms = latestSuccess;
        entry.last_http_code = 200;
        return entry;
    }
    entry.state = worstState;
    entry.failures = maxFailures;
    entry.last_http_code = errCode;
    entry.last_success_ms = latestSuccess;
    entry.next_retry_ms = earliestRetry;
    return entry;
}
}  // namespace

void DataSyncService::updateSyncSnapshot(AppState& state, bool nightModeLatched) const {
    const uint32_t globalMs = getEffectiveIntervalMs(-1, state.config, nightModeLatched);
    state.sync.location = snapshotSlot(locationSlot, globalMs, nightModeLatched, false);
    state.sync.screens[SCREEN_CALENDAR] = snapshotSlot(calendarSlot, globalMs, nightModeLatched, true);
    state.sync.screens[SCREEN_WEATHER] = snapshotSlot(weatherSlot, getEffectiveIntervalMs(state.config.custom_weather_int_min, state.config, nightModeLatched), nightModeLatched, true);
    state.sync.screens[SCREEN_AIR_QUALITY] = snapshotSlot(aqiSlot, getEffectiveIntervalMs(state.config.custom_aqi_int_min, state.config, nightModeLatched), nightModeLatched, true);
    state.sync.screens[SCREEN_DAYLIGHT] = snapshotSlot(daylightSlot, globalMs, nightModeLatched, true);
    state.sync.screens[SCREEN_MOON] = snapshotSlot(moonSlot, globalMs, nightModeLatched, true);
    state.sync.screens[SCREEN_ISS] = snapshotSlot(issSlot, getEffectiveIntervalMs(state.config.custom_iss_int_min, state.config, nightModeLatched), nightModeLatched, true);
    state.sync.screens[SCREEN_FLIGHT] = snapshotSlot(flightSlot, getEffectiveIntervalMs(state.config.custom_flight_int_min, state.config, nightModeLatched), nightModeLatched, true);
    state.sync.screens[SCREEN_POPULATION] = snapshotSlot(populationSlot, globalMs, nightModeLatched, true);
    state.sync.screens[SCREEN_STOCK] = snapshotMultiSlots(stockSlots, min(state.config.stock_count, MAX_MULTI_ENTRIES),
        getEffectiveIntervalMs(state.config.custom_stock_int_min, state.config, nightModeLatched), nightModeLatched);
    state.sync.screens[SCREEN_CRYPTO] = snapshotMultiSlots(cryptoSlots, min(state.config.crypto_count, MAX_MULTI_ENTRIES),
        getEffectiveIntervalMs(state.config.custom_crypto_int_min, state.config, nightModeLatched), nightModeLatched);
    state.sync.screens[SCREEN_CURRENCY] = snapshotMultiSlots(currencySlots, min(state.config.currency_count, MAX_MULTI_ENTRIES),
        getEffectiveIntervalMs(state.config.custom_currency_int_min, state.config, nightModeLatched), nightModeLatched);
}

bool DataSyncService::isDue(ScreenType screen, const Config& config, bool nightModeLatched) const {
    const uint32_t now = millis();
    switch (screen) {
        case SCREEN_WEATHER:
            return config.show_weather && weatherSlot.isPeriodicDue(now, getEffectiveIntervalMs(config.custom_weather_int_min, config, nightModeLatched), nightModeLatched);
        case SCREEN_AIR_QUALITY:
            return config.show_aqi && aqiSlot.isPeriodicDue(now, getEffectiveIntervalMs(config.custom_aqi_int_min, config, nightModeLatched), nightModeLatched);
        case SCREEN_ISS:
            return config.show_iss && issSlot.isPeriodicDue(now, getEffectiveIntervalMs(config.custom_iss_int_min, config, nightModeLatched), nightModeLatched);
        case SCREEN_FLIGHT:
            return config.show_flight && flightSlot.isPeriodicDue(now, getEffectiveIntervalMs(config.custom_flight_int_min, config, nightModeLatched), nightModeLatched);
        case SCREEN_STOCK: {
            if (!config.show_stock) return false;
            const uint32_t intervalMs = getEffectiveIntervalMs(config.custom_stock_int_min, config, nightModeLatched);
            const int count = min(config.stock_count, MAX_MULTI_ENTRIES);
            for (int i = 0; i < count; i++) {
                if (stockSlots[i].isPeriodicDue(now, intervalMs, nightModeLatched)) return true;
            }
            return false;
        }
        case SCREEN_CRYPTO: {
            if (!config.show_crypto) return false;
            const uint32_t intervalMs = getEffectiveIntervalMs(config.custom_crypto_int_min, config, nightModeLatched);
            const int count = min(config.crypto_count, MAX_MULTI_ENTRIES);
            for (int i = 0; i < count; i++) {
                if (cryptoSlots[i].isPeriodicDue(now, intervalMs, nightModeLatched)) return true;
            }
            return false;
        }
        case SCREEN_CURRENCY: {
            if (!config.show_currency) return false;
            const uint32_t intervalMs = getEffectiveIntervalMs(config.custom_currency_int_min, config, nightModeLatched);
            const int count = min(config.currency_count, MAX_MULTI_ENTRIES);
            for (int i = 0; i < count; i++) {
                if (currencySlots[i].isPeriodicDue(now, intervalMs, nightModeLatched)) return true;
            }
            return false;
        }
        default:
            return false;
    }
}

void DataSyncService::markFetched(ScreenType screen) {
    const uint32_t now = millis();
    switch (screen) {
        case SCREEN_WEATHER: weatherSlot.markSuccess(now); break;
        case SCREEN_AIR_QUALITY: aqiSlot.markSuccess(now); break;
        case SCREEN_ISS: issSlot.markSuccess(now); break;
        case SCREEN_FLIGHT: flightSlot.markSuccess(now); break;
        case SCREEN_DAYLIGHT: daylightSlot.markSuccess(now); break;
        case SCREEN_MOON: moonSlot.markSuccess(now); break;
        case SCREEN_POPULATION: populationSlot.markSuccess(now); break;
        case SCREEN_CALENDAR: calendarSlot.markSuccess(now); break;
        case SCREEN_STOCK:
            for (int i = 0; i < MAX_MULTI_ENTRIES; i++) stockSlots[i].markSuccess(now);
            break;
        case SCREEN_CRYPTO:
            for (int i = 0; i < MAX_MULTI_ENTRIES; i++) cryptoSlots[i].markSuccess(now);
            break;
        case SCREEN_CURRENCY:
            for (int i = 0; i < MAX_MULTI_ENTRIES; i++) currencySlots[i].markSuccess(now);
            break;
        default: break;
    }
}

void DataSyncService::requestImmediateBackgroundSync(bool refreshLocationAndTime) {
    configGeneration.fetch_add(1);
    resetAllSlots();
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

    const uint32_t now = millis();
    if (job->wifiOffline) {
        plan.retry(now);
        delete job;
        return;
    }

    // Per-service and per-item retries are tracked independently via ServiceRetry::Slot
    // so a failing endpoint backs off without blocking unrelated services.
    plan.completed(now, state.config.show_flight, false);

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
    if (job->refreshLocationAndTime && state.config.auto_detect) {
        if (job->locationUpdated) {
            locationSlot.markSuccess(now);
        } else {
            locationSlot.markFailure(now, job->errLocation);
        }
    }

    if (job->doDaylight) {
        if (job->updatedDaylight) {
            state.daylight = job->daylight;
            state.daylight.last_success_ms = now;
            daylightSlot.markSuccess(now);
        } else {
            daylightSlot.markFailure(now, job->errDaylight);
        }
    }
    if (job->doMoon) {
        if (job->updatedMoon) {
            state.moon = job->moon;
            state.moon.last_success_ms = now;
            moonSlot.markSuccess(now);
        } else {
            moonSlot.markFailure(now, job->errMoon);
        }
    }
    if (job->doPopulation) {
        if (job->updatedPopulation) {
            state.population = job->population;
            state.population.last_success_ms = now;
            populationSlot.markSuccess(now);
        } else {
            populationSlot.markFailure(now, job->errPopulation);
        }
    }
    if (job->doCalendar) {
        if (job->updatedCalendar) {
            state.calendar = job->calendar;
            state.calendar.last_success_ms = now;
            calendarSlot.markSuccess(now);
        } else {
            calendarSlot.markFailure(now, job->errCalendar);
        }
    }
    if (job->doWeather) {
        if (job->updatedWeather) {
            state.weather = job->weather;
            state.weather.last_success_ms = now;
            weatherSlot.markSuccess(now);
        } else {
            weatherSlot.markFailure(now, job->errWeather);
        }
    }
    if (job->doAqi) {
        if (job->updatedAqi) {
            state.aqi = job->aqi;
            state.aqi.last_success_ms = now;
            aqiSlot.markSuccess(now);
        } else {
            aqiSlot.markFailure(now, job->errAqi);
        }
    }
    if (job->doIss) {
        if (job->updatedIss) {
            state.iss = job->iss;
            issSlot.markSuccess(now);
        } else {
            issSlot.markFailure(now, job->errIss);
        }
    }
    if (job->doFlight) {
        if (job->updatedFlight) {
            state.flight = job->flight;
            state.flight.last_success_ms = now;
            flightSlot.markSuccess(now);
        } else {
            flightSlot.markFailure(now, job->errFlight);
        }
    }

    const int stockCount = min(state.config.stock_count, MAX_MULTI_ENTRIES);
    for (int i = 0; i < stockCount; i++) {
        if (!job->doStockItem[i]) continue;
        if (job->updatedStock[i]) {
            state.stocks[i] = job->stocks[i];
            state.stocks[i].last_success_ms = now;
            stockSlots[i].markSuccess(now);
        } else {
            stockSlots[i].markFailure(now, job->errStock[i]);
        }
    }

    const int cryptoCount = min(state.config.crypto_count, MAX_MULTI_ENTRIES);
    for (int i = 0; i < cryptoCount; i++) {
        if (!job->doCryptoItem[i]) continue;
        if (job->updatedCrypto[i]) {
            state.cryptos[i] = job->cryptos[i];
            state.cryptos[i].last_success_ms = now;
            cryptoSlots[i].markSuccess(now);
        } else {
            cryptoSlots[i].markFailure(now, job->errCrypto[i]);
        }
    }

    const int currencyCount = min(state.config.currency_count, MAX_MULTI_ENTRIES);
    for (int i = 0; i < currencyCount; i++) {
        if (!job->doCurrencyItem[i]) continue;
        if (job->updatedCurrency[i]) {
            state.currencies[i] = job->currencies[i];
            state.currencies[i].last_success_ms = now;
            currencySlots[i].markSuccess(now);
        } else {
            currencySlots[i].markFailure(now, job->errCurrency[i]);
        }
    }

    updateSyncSnapshot(state, job->nightModeLatched);
    delete job;
}

void DataSyncService::maybeStartBackgroundSync(AppState& state, bool nightModeLatched) {
    if (isBackgroundSyncRunning.load() || otaActive.load()) return;
    if (completedJob.load() != nullptr) return;
    const uint32_t now = millis();
    if (!plan.ready(now)) return;

    const bool flightOnly = plan.flightOnly();
    const bool fullRun = plan.full();
    const uint32_t globalIntervalMs = getEffectiveIntervalMs(-1, state.config, nightModeLatched);

    const bool doWeather = !flightOnly && isDue(SCREEN_WEATHER, state.config, nightModeLatched);
    const bool doAqi = !flightOnly && isDue(SCREEN_AIR_QUALITY, state.config, nightModeLatched);
    const bool doIss = !flightOnly && isDue(SCREEN_ISS, state.config, nightModeLatched);
    const bool doFlight = !fullRun && isDue(SCREEN_FLIGHT, state.config, nightModeLatched);

    bool doStockItem[MAX_MULTI_ENTRIES] = {};
    bool anyStock = false;
    if (!flightOnly && state.config.show_stock) {
        const uint32_t intervalMs = getEffectiveIntervalMs(state.config.custom_stock_int_min, state.config, nightModeLatched);
        const int count = min(state.config.stock_count, MAX_MULTI_ENTRIES);
        for (int i = 0; i < count; i++) {
            doStockItem[i] = stockSlots[i].isPeriodicDue(now, intervalMs, nightModeLatched);
            anyStock = anyStock || doStockItem[i];
        }
    }

    bool doCryptoItem[MAX_MULTI_ENTRIES] = {};
    bool anyCrypto = false;
    if (!flightOnly && state.config.show_crypto) {
        const uint32_t intervalMs = getEffectiveIntervalMs(state.config.custom_crypto_int_min, state.config, nightModeLatched);
        const int count = min(state.config.crypto_count, MAX_MULTI_ENTRIES);
        for (int i = 0; i < count; i++) {
            doCryptoItem[i] = cryptoSlots[i].isPeriodicDue(now, intervalMs, nightModeLatched);
            anyCrypto = anyCrypto || doCryptoItem[i];
        }
    }

    bool doCurrencyItem[MAX_MULTI_ENTRIES] = {};
    bool anyCurrency = false;
    if (!flightOnly && state.config.show_currency) {
        const uint32_t intervalMs = getEffectiveIntervalMs(state.config.custom_currency_int_min, state.config, nightModeLatched);
        const int count = min(state.config.currency_count, MAX_MULTI_ENTRIES);
        for (int i = 0; i < count; i++) {
            doCurrencyItem[i] = currencySlots[i].isPeriodicDue(now, intervalMs, nightModeLatched);
            anyCurrency = anyCurrency || doCurrencyItem[i];
        }
    }

    struct tm timeinfo;
    const bool hasLocalDate = !flightOnly && TimeService::tryGetLocalTime(timeinfo);
    bool doDaylight = false;
    bool doMoon = false;
    bool doPopulation = false;
    bool doCalendar = false;
    if (hasLocalDate) {
        const int current_year = timeinfo.tm_year + 1900;
        const int current_yday = timeinfo.tm_yday;
        if (state.config.show_daylight) {
            doDaylight = daylightSlot.isDailyDue(now, state.daylight.last_fetch_yday == current_yday, globalIntervalMs, nightModeLatched);
        }
        if (state.config.show_moon) {
            doMoon = moonSlot.isDailyDue(now, state.moon.last_fetch_yday == current_yday, globalIntervalMs, nightModeLatched);
        }
        if (state.config.show_population) {
            doPopulation = populationSlot.isDailyDue(now, state.population.last_fetch_yday == current_yday, globalIntervalMs, nightModeLatched);
        }
        if (state.config.show_calendar && state.config.calendar_show_holidays) {
            doCalendar = calendarSlot.isDailyDue(now, state.calendar.last_fetch_year == current_year, globalIntervalMs, nightModeLatched);
        }
    }

    const bool anyScreenDue = fullRun || doDaylight || doMoon || doPopulation || doCalendar ||
                              doWeather || doAqi || doIss || doFlight ||
                              anyStock || anyCrypto || anyCurrency;
    if (!anyScreenDue && !(dateSyncPending.load() && hasLocalDate)) return;

    PendingBgJob* job = new (std::nothrow) PendingBgJob();
    if (!job) {
        Serial.println("Background Task: Out of memory allocating sync snapshot.");
        plan.retry(now);
        return;
    }

    job->generation = configGeneration.load();
    job->config = state.config;
    job->nightModeLatched = nightModeLatched;
    job->refreshLocationAndTime = plan.refreshTime();
    job->flightOnly = flightOnly;
    job->prevDaylightYday = state.daylight.last_fetch_yday;
    job->prevMoonYday = state.moon.last_fetch_yday;
    job->prevPopYday = state.population.last_fetch_yday;
    job->prevCalYear = state.calendar.last_fetch_year;
    job->doDaylight = doDaylight;
    job->doMoon = doMoon;
    job->doPopulation = doPopulation;
    job->doCalendar = doCalendar;
    job->doWeather = doWeather;
    job->doAqi = doAqi;
    job->doIss = doIss;
    job->doFlight = doFlight;
    for (int i = 0; i < MAX_MULTI_ENTRIES; i++) {
        job->doStockItem[i] = doStockItem[i];
        job->doCryptoItem[i] = doCryptoItem[i];
        job->doCurrencyItem[i] = doCurrencyItem[i];
    }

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
        plan.retry(now);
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
            HttpFetch::clearLastCode();
            if (timeService.fetchLocationData(config)) {
                job->locationUpdated = true;
            } else {
                job->errLocation = HttpFetch::lastCode();
            }
        }
        timeService.syncNTP(config.timezone);
    }

    struct tm timeinfo;
    const bool hasLocalDate = !job->flightOnly && TimeService::tryGetLocalTime(timeinfo);
    if (!job->flightOnly) dateSyncPending.store(!hasLocalDate);
    if (hasLocalDate) {
        const int current_year = timeinfo.tm_year + 1900;
        const int current_yday = timeinfo.tm_yday;
        if (job->refreshLocationAndTime) {
            if (config.show_daylight && job->prevDaylightYday != current_yday) job->doDaylight = true;
            if (config.show_moon && job->prevMoonYday != current_yday) job->doMoon = true;
            if (config.show_population && job->prevPopYday != current_yday) job->doPopulation = true;
            if (config.show_calendar && config.calendar_show_holidays && job->prevCalYear != current_year) job->doCalendar = true;
        }
        if (job->doDaylight && config.show_daylight && job->prevDaylightYday != current_yday) {
            BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
            HttpFetch::clearLastCode();
            if (daylightService.fetchDaylight(config, job->daylight)) job->updatedDaylight = true;
            else job->errDaylight = HttpFetch::lastCode();
        }
        if (job->doMoon && config.show_moon && job->prevMoonYday != current_yday) {
            BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
            HttpFetch::clearLastCode();
            if (moonService.fetchMoon(config, job->moon)) job->updatedMoon = true;
            else job->errMoon = HttpFetch::lastCode();
        }
        if (job->doPopulation && config.show_population && job->prevPopYday != current_yday) {
            BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
            HttpFetch::clearLastCode();
            if (populationService.fetchPopulation(config, job->population)) job->updatedPopulation = true;
            else job->errPopulation = HttpFetch::lastCode();
        }
        if (job->doCalendar && config.show_calendar && config.calendar_show_holidays && job->prevCalYear != current_year) {
            BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
            HttpFetch::clearLastCode();
            calendarService.fetchHolidays(config.country_code, job->calendar);
            if (job->calendar.last_fetch_year == current_year) job->updatedCalendar = true;
            else job->errCalendar = HttpFetch::lastCode();
        }
    }

    if (job->doWeather) {
        BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
        HttpFetch::clearLastCode();
        if (weatherService.fetchWeather(config, job->weather, TimeService::getCurrentTime(config.time_format))) {
            job->updatedWeather = true;
        } else {
            job->errWeather = HttpFetch::lastCode();
        }
    }
    if (job->doAqi) {
        BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
        HttpFetch::clearLastCode();
        if (airQualityService.fetchAirQuality(config, job->aqi)) {
            job->updatedAqi = true;
        } else {
            job->errAqi = HttpFetch::lastCode();
        }
    }
    if (job->doIss) {
        BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
        HttpFetch::clearLastCode();
        if (issService.fetchIss(config, job->iss)) {
            job->updatedIss = true;
        } else {
            job->errIss = HttpFetch::lastCode();
        }
    }
    if (job->doFlight) {
        BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
        HttpFetch::clearLastCode();
        if (flightService.fetchFlights(config, job->flight)) {
            job->updatedFlight = true;
        } else {
            job->errFlight = HttpFetch::lastCode();
        }
    }

    const int stockCount = min(config.stock_count, MAX_MULTI_ENTRIES);
    for (int i = 0; i < stockCount; i++) {
        if (!job->doStockItem[i]) continue;
        BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
        HttpFetch::clearLastCode();
        if (stockService.fetchStock(config.stock_symbols[i], job->stocks[i])) {
            job->updatedStock[i] = true;
        } else {
            job->errStock[i] = HttpFetch::lastCode();
        }
    }

    const int cryptoCount = min(config.crypto_count, MAX_MULTI_ENTRIES);
    for (int i = 0; i < cryptoCount; i++) {
        if (!job->doCryptoItem[i]) continue;
        BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
        HttpFetch::clearLastCode();
        if (cryptoService.fetchPrice(config.crypto_ids[i], job->cryptos[i])) {
            job->updatedCrypto[i] = true;
        } else {
            job->errCrypto[i] = HttpFetch::lastCode();
        }
    }

    const int currencyCount = min(config.currency_count, MAX_MULTI_ENTRIES);
    for (int i = 0; i < currencyCount; i++) {
        if (!job->doCurrencyItem[i]) continue;
        BackgroundNetwork::Lock lock(BackgroundNetwork::connection);
        HttpFetch::clearLastCode();
        if (currencyService.fetchRate(config.currency_bases[i], config.currency_targets[i], job->currencies[i])) {
            job->updatedCurrency[i] = true;
        } else {
            job->errCurrency[i] = HttpFetch::lastCode();
        }
    }

    BackgroundNetwork::sampleStack(BackgroundNetwork::syncStack);
    Serial.println("Background Task: Updates complete.");
    bambuService.resumeTlsAfterSync();
    completedJob.store(job);
    isBackgroundSyncRunning.store(false);
    vTaskDelete(NULL);
}
