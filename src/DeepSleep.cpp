#include "DeepSleep.h"

#include <driver/rtc_io.h>
#include <esp_sleep.h>

[[maybe_unused]] static const char *TAG = "sleep";

// Time for the last log lines to get out before USB goes down.
constexpr uint32_t LOG_FLUSH_MS = 100;

bool DeepSleep::wokeByButton() const
{
  return esp_reset_reason() == ESP_RST_DEEPSLEEP && (esp_sleep_get_wakeup_causes() & BIT(ESP_SLEEP_WAKEUP_EXT0));
}

bool DeepSleep::wokeByTimer() const
{
  return esp_reset_reason() == ESP_RST_DEEPSLEEP && (esp_sleep_get_wakeup_causes() & BIT(ESP_SLEEP_WAKEUP_TIMER));
}

void DeepSleep::enter(uint32_t maxMs)
{
  gpio_num_t pin = (gpio_num_t)_buttonPin;
  // The normal pull-up is off during deep sleep; the RTC one stays on.
  rtc_gpio_pullup_en(pin);
  rtc_gpio_pulldown_dis(pin);
  esp_err_t err = esp_sleep_enable_ext0_wakeup(pin, 0); // 0 = wake on low
  if (err != ESP_OK)
  {
    // Sleeping now would need a reset to wake up, so restart instead.
    ESP_LOGE(TAG, "GPIO%u can't wake the board (%s), restarting", _buttonPin, esp_err_to_name(err));
    delay(LOG_FLUSH_MS);
    esp_restart();
  }

  if (maxMs != 0)
  {
    esp_sleep_enable_timer_wakeup((uint64_t)maxMs * 1000); // in microseconds
    ESP_LOGW(TAG, "Going to sleep for %u s; press the button to wake up sooner", maxMs / 1000);
  }
  else
  {
    ESP_LOGW(TAG, "Going to sleep; press the button to wake up");
  }
  delay(LOG_FLUSH_MS);
  esp_deep_sleep_start();
}
