#ifndef DATA_SYNC_SERVICE_H
#define DATA_SYNC_SERVICE_H

#include <atomic>
#include <cstdint>
#include <optional>

#include "structs.h"

class DataSyncService {
public:
    bool isGlobalSyncDue(const Config& config, bool nightModeLatched) const;
    void markGlobalSynced();
    bool isDue(ScreenType screen, const Config& config, bool nightModeLatched) const;
    void markFetched(ScreenType screen);
    void runFullSync(AppState& state);
    void requestImmediateBackgroundSync(bool refreshLocationAndTime = true);
    void maybeStartBackgroundSync(AppState& state, bool nightModeLatched);
    void applyPendingBackgroundResult(AppState& state);
    void bumpConfigGeneration();
    void setOtaActive(bool active);
    bool isOtaActive() const { return otaActive.load(); }
    bool isSyncRunning() const;

private:
    struct PendingBgJob {
        uint32_t generation = 0;
        Config config;
        bool nightModeLatched = false;
        bool dueGlobalAtStart = false;
        bool refreshLocationAndTime = false;
        bool locationUpdated = false;
        bool wifiOffline = false;
        bool anyFailed = false;

        int prevDaylightYday = -1;
        int prevMoonYday = -1;
        int prevPopYday = -1;
        int prevCalYear = -1;

        bool doWeather = false;
        bool doAqi = false;
        bool doIss = false;
        bool doFlight = false;
        bool doStock = false;
        bool doCrypto = false;
        bool doCurrency = false;

        bool updatedDaylight = false;
        bool updatedMoon = false;
        bool updatedPopulation = false;
        bool updatedCalendar = false;
        bool updatedWeather = false;
        bool updatedAqi = false;
        bool updatedIss = false;
        bool updatedFlight = false;
        bool allStocksOk = false;
        bool allCryptosOk = false;
        bool allCurrenciesOk = false;
        bool updatedStock[MAX_MULTI_ENTRIES] = {};
        bool updatedCrypto[MAX_MULTI_ENTRIES] = {};
        bool updatedCurrency[MAX_MULTI_ENTRIES] = {};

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

    static const int NIGHT_INTERVAL_MULTIPLIER = 10;
    static const unsigned long RETRY_BACKOFF_MS = 30000;

    FetchTrackers trackers;

    std::atomic<bool> isBackgroundSyncRunning{false};
    std::atomic<bool> otaActive{false};
    std::atomic<bool> dateSyncPending{true};
    std::atomic<bool> immediateSyncPending{false};
    std::atomic<bool> immediateLocationTimeRefresh{false};
    std::atomic<uint32_t> configGeneration{1};
    std::atomic<PendingBgJob*> completedJob{nullptr};
    PendingBgJob* inFlightJob = nullptr;
    std::optional<unsigned long> lastFailedAttempt;

    unsigned long getGlobalIntervalMs(const Config& config, bool nightModeLatched) const;
    bool isFetchDue(unsigned long lastFetch, int customMin, const Config& config, bool nightModeLatched) const;

    static void backgroundSyncTaskTrampoline(void* parameter);
    void runBackgroundSyncBody();
};

#endif
