#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

#include "ConfigImport.h"

namespace {

std::string buildMaximalConfigJson(bool legacyFormat) {
    std::string cfg = "{";
    cfg += "\"network\":{\"device_id\":\"tinytosh-a590\",\"ip_address\":\"192.168.10.121\"},";
    cfg += "\"hardware\":{\"sda_pin\":8,\"scl_pin\":9,\"button_pin\":10,\"button_type\":\"touch\"},";
    cfg += "\"general\":{\"refresh_min\":15,\"time_format\":\"24\",\"auto_detect\":0,"
           "\"latitude\":55.7558,\"longitude\":37.6173,\"country\":\"Russia\","
           "\"country_code\":\"RU\",\"city\":\"Moscow\",\"timezone\":\"Europe/Moscow\","
           "\"date_display\":1";
    if (!legacyFormat) {
        cfg += ",\"ui_lang\":\"ru\",\"display_lang\":\"ru\"";
    }
    cfg += "},";
    cfg += "\"theme\":{\"bg\":\"#000000\",\"card\":\"#111111\",\"accent\":\"#ffffff\",\"text\":\"#ffffff\"},";
    cfg += "\"night\":{\"mode\":1,\"start\":\"23:00\",\"end\":\"06:00\",\"action\":1,\"dim_start\":\"22:00\"},";
    cfg += "\"screens\":{\"auto_cycle\":1,\"interval_sec\":15,\"anim_mask\":62,"
           "\"show_time\":1,\"show_calendar\":1,\"show_weather\":1,\"show_aqi\":1,"
           "\"show_daylight\":1,\"show_moon\":1,\"show_iss\":1,\"show_flight\":1,"
           "\"show_population\":1,\"show_pc\":1,\"show_media\":1,\"show_stock\":1,"
           "\"show_crypto\":1,\"show_currency\":1,\"show_bambu\":1,"
           "\"hide_empty_pc\":1,\"hide_empty_media\":1,\"hide_empty_bambu\":1,\"hide_empty_flight\":1,";
    if (legacyFormat) {
        cfg += "\"order\":\"0,1,2,3,4,5,6,7,8,9,10,11,12,13,14\"";
    } else {
        cfg += "\"show_pixel_mac\":1,\"pixel_mac_reactions\":1,"
               "\"order\":\"15,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14\"";
    }
    cfg += "},";
    cfg += "\"calendar\":{\"start_day\":\"mon\",\"show_holidays\":1,\"minimal\":0},";
    cfg += "\"weather\":{\"temp_unit\":\"C\",\"round_temps\":1,\"show_header\":0,\"custom_sync_min\":10,"
           "\"values\":[\"feels\",\"humidity\",\"wind\",\"precip\",\"pressure\",\"visibility\"]},";
    cfg += "\"aqi\":{\"type\":\"US\",\"show_header\":0,\"custom_sync_min\":15,"
           "\"values\":[\"pm25\",\"pm10\",\"no2\",\"co\",\"so2\",\"o3\"]},";
    cfg += "\"daylight\":{\"minimal\":0},";
    cfg += "\"moon\":{\"minimal\":0},";
    cfg += "\"iss\":{\"mode\":\"map\",\"units\":\"kilometers\",\"custom_sync_min\":1},";
    cfg += "\"flight\":{\"mode\":\"radar\",\"radius_nm\":25,\"units\":\"aviation\","
           "\"primary_info\":\"callsign\",\"secondary_info\":\"alt\",\"custom_sync_min\":1},";
    cfg += "\"population\":{\"show_world\":1,\"show_country\":1},";
    cfg += "\"stocks\":{\"fn\":1,\"custom_sync_min\":15,\"symbols\":[\"AAPL\",\"MSFT\",\"NVDA\",\"GOOG\",\"AMZN\"]},";
    cfg += "\"crypto\":{\"fn\":1,\"custom_sync_min\":15,\"ids\":[90,80,48543,2710,58]},";
    cfg += "\"currency\":{\"fn\":1,\"custom_sync_min\":30,"
           "\"bases\":[\"usd\",\"eur\",\"gbp\",\"cny\",\"jpy\"],"
           "\"targets\":[\"rub\",\"rub\",\"usd\",\"rub\",\"usd\"],"
           "\"multipliers\":[1,1,1,10,100]},";
    cfg += "\"printer\":{\"ip\":\"192.168.10.50\",\"sn\":\"01P00A123456789\",\"code\":\"12345678\"}";
    cfg += "}";
    return cfg;
}

std::string buildFullAppStateBackupJson(bool legacyFormat) {
    std::string out = "{\"config\":";
    out += buildMaximalConfigJson(legacyFormat);
    out += ",\"status\":{";
    out += "\"general\":{\"time\":\"12:34\",\"date\":\"15 декабря 2026\",\"fw_version\":\"1.4.1\"},";
    out += "\"calendar\":{\"count\":12},";
    out += "\"weather\":{\"update_time\":\"12:30\",\"temp\":\"-2.5\",\"apparent_temperature\":\"-6.0\","
           "\"humidity\":\"78\",\"wind_speed\":\"4.2\",\"weather_code\":3,"
           "\"precipitation_probability\":\"20\",\"pressure\":\"1014\",\"visibility\":\"10.0\",\"age_sec\":120},";
    out += "\"aqi\":{\"index\":\"42\",\"status\":\"Good\",\"pm25\":\"9.1\",\"pm10\":\"14.2\","
           "\"no2\":\"8.5\",\"co\":\"210.0\",\"co2\":\"415.0\",\"so2\":\"1.2\",\"o3\":\"38.0\","
           "\"dust\":\"3.0\",\"uv\":\"1.5\",\"ch4\":\"1850.0\",\"age_sec\":120},";
    out += "\"daylight\":{\"sunrise\":\"08:52\",\"sunset\":\"15:57\",\"solar_noon\":\"12:24\",\"day_length\":\"7h 5m\"},";
    out += "\"moon\":{\"rise\":\"10:15\",\"set\":\"20:40\",\"phase\":\"Waxing Crescent\",\"illum\":34},";
    out += "\"iss\":{\"over\":\"Pacific Ocean\",\"lat\":\"12.34\",\"lon\":\"-145.67\","
           "\"altitude\":\"420 km\",\"velocity\":\"27600 km/h\",\"distance\":\"8420 km\","
           "\"visibility\":\"daylight\",\"age_sec\":30},";
    out += "\"flight\":{\"count\":4,\"callsign\":\"AFL123\",\"route\":\"SVO -> LED\",\"age_sec\":15},";
    out += "\"population\":{\"world_live\":\"8200000000\",\"world_growth\":\"0.88\","
           "\"country_live\":\"144000000\",\"country_growth\":\"-0.25\"},";
    out += "\"stocks\":{\"data\":[{\"symbol\":\"AAPL\",\"price\":\"225.50\",\"change\":\"1.25\"},"
           "{\"symbol\":\"MSFT\",\"price\":\"430.10\",\"change\":\"-0.45\"},"
           "{\"symbol\":\"NVDA\",\"price\":\"138.90\",\"change\":\"3.10\"},"
           "{\"symbol\":\"GOOG\",\"price\":\"185.20\",\"change\":\"0.80\"},"
           "{\"symbol\":\"AMZN\",\"price\":\"210.40\",\"change\":\"1.15\"}]},";
    out += "\"crypto\":{\"data\":[{\"symbol\":\"BTC\",\"price\":\"98500\",\"change\":\"2.4\"},"
           "{\"symbol\":\"ETH\",\"price\":\"3850\",\"change\":\"1.9\"},"
           "{\"symbol\":\"SOL\",\"price\":\"220\",\"change\":\"4.5\"},"
           "{\"symbol\":\"BNB\",\"price\":\"690\",\"change\":\"0.8\"},"
           "{\"symbol\":\"XRP\",\"price\":\"2.4\",\"change\":\"-1.2\"}]},";
    out += "\"currency\":{\"data\":[{\"base_text\":\"1 USD\",\"target_text\":\"99.50 RUB\"},"
           "{\"base_text\":\"1 EUR\",\"target_text\":\"104.20 RUB\"},"
           "{\"base_text\":\"1 GBP\",\"target_text\":\"1.27 USD\"},"
           "{\"base_text\":\"10 CNY\",\"target_text\":\"137.1 RUB\"},"
           "{\"base_text\":\"100 JPY\",\"target_text\":\"0.65 USD\"}]},";
    out += "\"pc\":{\"cpu\":\"32.5\",\"net\":\"1024\",\"ram\":\"54.2\",\"disk\":\"12.0\",\"status\":\"Paired to PC\"},";
    out += "\"media\":{\"status\":\"playing\",\"name\":\"Track Name\",\"author\":\"Artist\",\"album\":\"Album\"},";
    out += "\"printer\":{\"status\":\"RUNNING\",\"progress\":64,\"time\":45,\"layer\":120,\"total_layers\":200,"
           "\"nozzle\":\"220.0\",\"nozzle_target\":\"220.0\",\"bed\":\"60.0\",\"bed_target\":\"60.0\","
           "\"fan_part\":80,\"fan_aux\":30}";
    out += "}}";
    return out;
}

void testDirectCurrentBackup() {
    std::string buf = buildMaximalConfigJson(false);
    assert(ConfigImport::isValidBodySize(buf.size()));

    DynamicJsonDocument doc(ConfigImport::IMPORT_DOC_CAPACITY);
    JsonObject cfgObj;
    auto st = ConfigImport::extractConfigObject(&buf[0], buf.size(), doc, cfgObj);
    assert(st == ConfigImport::ExtractStatus::Ok);
    assert(!doc.overflowed());
    assert(strcmp(cfgObj["general"]["city"].as<const char*>(), "Moscow") == 0);
    assert(cfgObj["screens"]["show_pixel_mac"].as<int>() == 1);
    assert(cfgObj["stocks"]["symbols"].size() == 5);
    std::printf("  direct v1.4.1 backup: body=%zu B, zero-copy doc=%zu / %zu B\n",
                buf.size(), doc.memoryUsage(), ConfigImport::IMPORT_DOC_CAPACITY);
}

void testWrappedFullBackup() {
    std::string buf = buildFullAppStateBackupJson(false);
    assert(ConfigImport::isValidBodySize(buf.size()));

    DynamicJsonDocument doc(ConfigImport::IMPORT_DOC_CAPACITY);
    JsonObject cfgObj;
    auto st = ConfigImport::extractConfigObject(&buf[0], buf.size(), doc, cfgObj);
    assert(st == ConfigImport::ExtractStatus::Ok);
    assert(!doc.overflowed());
    assert(strcmp(cfgObj["printer"]["sn"].as<const char*>(), "01P00A123456789") == 0);
    assert(cfgObj["currency"]["bases"].size() == 5);
    std::printf("  wrapped full /update backup: body=%zu B, zero-copy doc=%zu / %zu B\n",
                buf.size(), doc.memoryUsage(), ConfigImport::IMPORT_DOC_CAPACITY);
}

void testLegacyBackups() {
    // 1. Flat legacy backup (pre-1.4.0, no ui_lang / display_lang / pixel_mac / 15-screen order)
    {
        std::string buf = buildMaximalConfigJson(true);
        DynamicJsonDocument doc(ConfigImport::IMPORT_DOC_CAPACITY);
        JsonObject cfgObj;
        auto st = ConfigImport::extractConfigObject(&buf[0], buf.size(), doc, cfgObj);
        assert(st == ConfigImport::ExtractStatus::Ok);
        assert(!doc.overflowed());
        assert(!cfgObj["general"].containsKey("ui_lang"));
        assert(!cfgObj["screens"].containsKey("show_pixel_mac"));
        assert(strcmp(cfgObj["screens"]["order"].as<const char*>(),
                      "0,1,2,3,4,5,6,7,8,9,10,11,12,13,14") == 0);
    }
    // 2. Wrapped legacy backup
    {
        std::string buf = buildFullAppStateBackupJson(true);
        DynamicJsonDocument doc(ConfigImport::IMPORT_DOC_CAPACITY);
        JsonObject cfgObj;
        auto st = ConfigImport::extractConfigObject(&buf[0], buf.size(), doc, cfgObj);
        assert(st == ConfigImport::ExtractStatus::Ok);
        assert(!doc.overflowed());
        assert(strcmp(cfgObj["general"]["country_code"].as<const char*>(), "RU") == 0);
    }
}

void testInvalidInputs() {
    assert(!ConfigImport::isValidBodySize(0));
    assert(!ConfigImport::isValidBodySize(1));
    assert(ConfigImport::isValidBodySize(2));
    assert(ConfigImport::isValidBodySize(8192));
    assert(!ConfigImport::isValidBodySize(8193));

    {
        std::string buf = "{";
        DynamicJsonDocument doc(ConfigImport::IMPORT_DOC_CAPACITY);
        JsonObject cfgObj;
        assert(ConfigImport::extractConfigObject(&buf[0], buf.size(), doc, cfgObj) ==
               ConfigImport::ExtractStatus::InvalidSize);
    }
    {
        std::string buf = "{broken json";
        DynamicJsonDocument doc(ConfigImport::IMPORT_DOC_CAPACITY);
        JsonObject cfgObj;
        assert(ConfigImport::extractConfigObject(&buf[0], buf.size(), doc, cfgObj) ==
               ConfigImport::ExtractStatus::InvalidJson);
    }
    {
        std::string buf = "[1,2,3]";
        DynamicJsonDocument doc(ConfigImport::IMPORT_DOC_CAPACITY);
        JsonObject cfgObj;
        assert(ConfigImport::extractConfigObject(&buf[0], buf.size(), doc, cfgObj) ==
               ConfigImport::ExtractStatus::InvalidJson);
    }
    {
        std::string buf = "{\"foo\":\"bar\"}";
        DynamicJsonDocument doc(ConfigImport::IMPORT_DOC_CAPACITY);
        JsonObject cfgObj;
        assert(ConfigImport::extractConfigObject(&buf[0], buf.size(), doc, cfgObj) ==
               ConfigImport::ExtractStatus::NoKnownSection);
    }
    {
        std::string buf = "{\"general\":\"not_an_object\"}";
        DynamicJsonDocument doc(ConfigImport::IMPORT_DOC_CAPACITY);
        JsonObject cfgObj;
        assert(ConfigImport::extractConfigObject(&buf[0], buf.size(), doc, cfgObj) ==
               ConfigImport::ExtractStatus::NoKnownSection);
    }
    {
        std::string buf = "{\"config\":123}";
        DynamicJsonDocument doc(ConfigImport::IMPORT_DOC_CAPACITY);
        JsonObject cfgObj;
        assert(ConfigImport::extractConfigObject(&buf[0], buf.size(), doc, cfgObj) ==
               ConfigImport::ExtractStatus::NoKnownSection);
    }
}

}  // namespace

int main() {
    testDirectCurrentBackup();
    testWrappedFullBackup();
    testLegacyBackups();
    testInvalidInputs();
    std::printf("config_import_test: OK\n");
    return 0;
}
