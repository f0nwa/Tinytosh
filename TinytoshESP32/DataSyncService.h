#ifndef DATA_SYNC_SERVICE_H
#define DATA_SYNC_SERVICE_H

#include <atomic>
#include <cstdint>
#include "ServiceRetry.h"
#include "SyncPlan.h"

#include "structs.h"

class DataSyncService {
public:
    bool isDue(ScreenType screen, const Config& config, bool nightModeLatched) const;
    void markFetched(ScreenType screen);
    void requestImmediateBackgroundSync(bool refreshLocationAndTime = true);
    void maybeStartBackgroundSync(AppState& state, bool nightModeLatched);
    void applyPendingBackgroundResult(AppState& state);
    void setOtaActive(bool active);
    bool isOtaActive() const { return otaActive.load(); }
    bool isSyncRunning() const;

private:
    struct PendingBgJob {
        uint32_t generation = 0;
        Config config;
        bool nightModeLatched = false;
        bool refreshLocationAndTime = false;
        bool locationUpdated = false;
        bool wifiOffline = false;

        int prevDaylightYday = -1;
        int prevMoonYday = -1;
        int prevPopYday = -1;
        int prevCalYear = -1;

        bool doDaylight = false;
        bool doMoon = false;
        bool doPopulation = false;
        bool doCalendar = false;
        bool doWeather = false;
        bool doAqi = false;
        bool doIss = false;
        bool doFlight = false;
        bool flightOnly = false;
        bool doStockItem[MAX_MULTI_ENTRIES] = {};
        bool doCryptoItem[MAX_MULTI_ENTRIES] = {};
        bool doCurrencyItem[MAX_MULTI_ENTRIES] = {};

        bool updatedDaylight = false;
        bool updatedMoon = false;
        bool updatedPopulation = false;
        bool updatedCalendar = false;
        bool updatedWeather = false;
        bool updatedAqi = false;
        bool updatedIss = false;
        bool updatedFlight = false;
        bool updatedStock[MAX_MULTI_ENTRIES] = {};
        bool updatedCrypto[MAX_MULTI_ENTRIES] = {};
        bool updatedCurrency[MAX_MULTI_ENTRIES] = {};

        int16_t errLocation = 0;
        int16_t errDaylight = 0;
        int16_t errMoon = 0;
        int16_t errPopulation = 0;
        int16_t errCalendar = 0;
        int16_t errWeather = 0;
        int16_t errAqi = 0;
        int16_t errIss = 0;
        int16_t errFlight = 0;
        int16_t errStock[MAX_MULTI_ENTRIES] = {};
        int16_t errCrypto[MAX_MULTI_ENTRIES] = {};
        int16_t errCurrency[MAX_MULTI_ENTRIES] = {};

        DaylightData daylight;
        MoonData moon;
        PopulationData population;
        CalendarData calendar;
        WeatherData weather;
        AirQualityData aqi;
        IssData iss;
        FlightData flight;
        StockData stocks[MAX_MULTI_ENTRIES];
        CryptoData cryptos[MAX_MULTI_ENTRIES];
        CurrencyData currencies[MAX_MULTI_ENTRIES];
    };

    static const int NIGHT_INTERVAL_MULTIPLIER = ServiceRetry::NIGHT_MULTIPLIER;

    ServiceRetry::Slot locationSlot;
    ServiceRetry::Slot weatherSlot;
    ServiceRetry::Slot aqiSlot;
    ServiceRetry::Slot issSlot;
    ServiceRetry::Slot flightSlot;
    ServiceRetry::Slot daylightSlot;
    ServiceRetry::Slot moonSlot;
    ServiceRetry::Slot populationSlot;
    ServiceRetry::Slot calendarSlot;
    ServiceRetry::Slot stockSlots[MAX_MULTI_ENTRIES];
    ServiceRetry::Slot cryptoSlots[MAX_MULTI_ENTRIES];
    ServiceRetry::Slot currencySlots[MAX_MULTI_ENTRIES];

    std::atomic<bool> isBackgroundSyncRunning{false};
    std::atomic<bool> otaActive{false};
    std::atomic<bool> dateSyncPending{true};
    std::atomic<uint32_t> configGeneration{1};
    std::atomic<PendingBgJob*> completedJob{nullptr};
    PendingBgJob* inFlightJob = nullptr;
    SyncPlan plan;

    uint32_t getEffectiveIntervalMs(int customMin, const Config& config, bool nightModeLatched) const;
    void resetAllSlots();
    void updateSyncSnapshot(AppState& state, bool nightModeLatched) const;

    static void backgroundSyncTaskTrampoline(void* parameter);
    void runBackgroundSyncBody();
};

#endif
