#include "ConfigManager.h"

#include <Arduino.h>

#include "JsonSerializer.h"

ConfigManager::ConfigManager(const char* ns) : PREF_NAMESPACE(ns) {}

void ConfigManager::loadConfig(Config& config) {
  String json;
  if (preferences.begin(PREF_NAMESPACE, true)) {
      json = preferences.getString("cfg_json", "");
      preferences.end();
  }

  if (json.length() > 0) {
      AppState tempState;
      tempState.config = config;
      if (JsonSerializer::parseConfig(json.c_str(), tempState)) {
          config = tempState.config;
          Serial.println("ConfigManager: Configuration loaded from NVS JSON.");
          return;
      }
      Serial.println("ConfigManager: Stored cfg_json is invalid. Resetting to defaults.");
  } else {
      Serial.println("ConfigManager: No JSON found. Initializing fresh defaults.");
  }

  clearAllPreferences();
  saveConfig(config);
  Serial.println("ConfigManager: Memory initialized with fresh JSON defaults.");
}

bool ConfigManager::saveConfig(const Config& config) {
  Serial.println("ConfigManager: Saving config to NVS JSON...");
  String json = JsonSerializer::buildConfigJson(config);
  if (json.length() == 0) {
      Serial.println("ConfigManager: Serialization failed; keeping existing NVS config.");
      return false;
  }

  if (!preferences.begin(PREF_NAMESPACE, false)) {
      Serial.println("ConfigManager: Failed to open NVS namespace for write.");
      return false;
  }

  // Reclaim NVS space if an older build stored cfg_prev
  if (preferences.isKey("cfg_prev")) {
      preferences.remove("cfg_prev");
  }

  size_t written = preferences.putString("cfg_json", json);
  preferences.end();
  if (written == 0) {
      Serial.println("ConfigManager: Failed to write cfg_json to NVS.");
      return false;
  }
  Serial.println("ConfigManager: Config saved.");
  return true;
}

void ConfigManager::clearAllPreferences() {
  preferences.begin(PREF_NAMESPACE, false);
  preferences.clear();
  preferences.end();
  Serial.println("ConfigManager: Preferences completely cleared!");
}
