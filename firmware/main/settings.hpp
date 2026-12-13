#pragma once
#include "esp_err.h"
#include "settings_validate.hpp"

namespace air {
esp_err_t settings_load(Settings& s);  // missing/bad blob -> defaults, ESP_OK
esp_err_t settings_save(const Settings& s);
esp_err_t settings_erase();            // factory reset: whole "air" namespace
// If embedded config.json hash differs from NVS "cfg_hash": overlay non-empty fields, validate, save, store hash.
bool settings_apply_embedded(Settings& s);
}  // namespace air
