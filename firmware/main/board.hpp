#pragma once
#include <cstdint>
#include "sdkconfig.h"
#include "driver/gpio.h"

namespace air {
#if defined(CONFIG_IDF_TARGET_ESP32C6)
constexpr gpio_num_t kSda = GPIO_NUM_6;
constexpr gpio_num_t kScl = GPIO_NUM_7;
constexpr gpio_num_t kJumper = GPIO_NUM_2;
constexpr const char* kIdPrefix = "c6-";
constexpr uint16_t kSbufCap = 800;
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
constexpr gpio_num_t kSda = GPIO_NUM_8;
constexpr gpio_num_t kScl = GPIO_NUM_9;
constexpr gpio_num_t kJumper = GPIO_NUM_4;
constexpr const char* kIdPrefix = "s3-";
constexpr uint16_t kSbufCap = 400;
#else
#error "Unsupported target: only esp32c6 and esp32s3"
#endif
}  // namespace air
