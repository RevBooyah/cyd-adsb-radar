#include <Arduino.h>
#include <TFT_eSPI.h>
#include <WiFi.h>
#include <XPT2046_Bitbang.h>

#include <string>

#include "feed_client.h"
#include "provisioning.h"
#include "radar_core.h"
#include "radar_renderer.h"
#include "settings.h"
#include "settings_nvs.h"
#include "touch_tap.h"

static TFT_eSPI tft;
static RadarRenderer renderer(tft);
static radar::Model model;
static radar::Settings settings;
static SemaphoreHandle_t modelMutex = nullptr;
static TaskHandle_t netTaskHandle = nullptr;
// Latest weather, guarded by modelMutex like the model.
static wx::Weather weather;
static bool haveWeather = false;
static uint32_t weatherMs = 0;
static const uint32_t WX_PERIOD_MS = 15UL * 60UL * 1000UL;
static const uint32_t WX_RETRY_MS = 2UL * 60UL * 1000UL;
static const uint32_t WX_MAX_AGE_MS = 60UL * 60UL * 1000UL;  // older is not shown
// Recent lookup results, guarded by modelMutex. A ring, so two aircraft
// trading places as "nearest" do not cause a lookup each time.
static radar::Detail details[6];
static size_t detailNext = 0;
static const float NM_PER_MILE = 0.868976f;
static const uint32_t LOOKUP_RETRY_MS = 30000;
static volatile bool wxReset = false;  // settings changed: refetch weather now

// CYD touch SPI: CLK 25, MOSI 32, MISO 39, CS 33 (separate from the display bus).
static XPT2046_Bitbang touch(32, 39, 25, 33);

static const uint8_t BOOT_PIN = 0;  // ESP32 BOOT button
static const uint32_t SHORT_PRESS_MS = 60;
static const uint32_t LONG_PRESS_MS = 3000;
static const uint32_t FRAME_MS = 33;  // ~30 fps

static const uint32_t RANGE_SHOW_MS = 1500;  // big range readout after a change
static const uint32_t RANGE_SAVE_MS = 3000;  // save once cycling settles
static uint32_t rangeChangedMs = 0;
static bool rangeChanged = false, rangeDirty = false;

// The NVS write is deferred: it rewrites every setting and stalls flash, so
// stepping through several ranges should cost one write, not one per press.
static void cycleRange(uint32_t now) {
  settings.range = radar::nextRange(settings.range);
  rangeChangedMs = now;
  rangeChanged = rangeDirty = true;
}

// Any tap cycles range, so no coordinate calibration is needed. Fires on
// touch-down (see TapDetector) so the response is immediate.
static void pollTouch(uint32_t now) {
  static radar::TapDetector tap;
  if (tap.update(touch.getTouch().zRaw > 0)) cycleRange(now);
}

static void applyZone() {
  setenv("TZ", radar::ZONES[settings.zone].tz, 1);
  tzset();
}

static void enterProvisioning() {
  if (netTaskHandle) vTaskSuspend(netTaskHandle);
  renderer.message("SETUP", "Join Wi-Fi:", "CYD-Radar-Setup", "then open a browser");
  radar::Settings out;
  radar::runProvisioning(out, settings);
  // Saved or timed out: setup mode shut down station Wi-Fi, so start clean.
  ESP.restart();
}

// Runs on core 0 so HTTP never blocks the radar animation on core 1.
static void networkTask(void*) {
  bool centerDone = false;
  uint32_t lastCenterTry = 0;
  radar::Geo center;
  bool wxTried = false;
  bool feedTried = false, feedOk = false;
  uint32_t lastWxTry = 0, wxWait = 0;
  bool lookupFailed = false;
  uint32_t lookupFailMs = 0;
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.reconnect();
      vTaskDelay(pdMS_TO_TICKS(2000));
      continue;
    }

    const uint32_t now = millis();
    if (!centerDone && now - lastCenterTry >= 10000) {
      lastCenterTry = now;
      const std::string ru = radar::receiverUrl(settings.feedUrl);
      radar::Geo c;
      if (!ru.empty() && radar::fetchReceiverCenter(ru.c_str(), c)) {
        if (xSemaphoreTake(modelMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
          model.setCenter(c);
          center = c;
          Serial.println(F("receiver center: ok"));
          xSemaphoreGive(modelMutex);
          centerDone = true;
        }
      }
    }

    radar::FetchResult fr = radar::fetchAircraft(settings.feedUrl, centerDone ? &center : nullptr,
                                               settings.hideGround);
    if (!feedTried || fr.ok != feedOk) {  // log changes only, not every poll
      feedTried = true;
      feedOk = fr.ok;
      if (fr.ok) Serial.printf("feed: ok, %u aircraft, largest free block %u\n",
                               static_cast<unsigned>(fr.count), ESP.getMaxAllocHeap());
      else Serial.println(F("feed: fetch failed"));
    }
    if (fr.ok) {
      if (xSemaphoreTake(modelMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        model.update(fr.obs, fr.count, fr.epoch, millis());
        xSemaphoreGive(modelMutex);
      }
    }

    // Look up the nearest aircraft inside the detail ring, once per aircraft.
    if (settings.lookupUrl[0] && settings.detailMiles > 0 &&
        (!lookupFailed || millis() - lookupFailMs >= LOOKUP_RETRY_MS)) {
      char hex[9] = {}, callsign[9] = {};
      if (xSemaphoreTake(modelMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        const int i = radar::nearestWithin(model, settings.detailMiles * NM_PER_MILE);
        if (i >= 0) {
          const radar::Observation& o = model.aircraft[i].current;
          bool known = false;
          for (const radar::Detail& d : details)
            known |= !strcmp(d.hex, o.hex) && !strcmp(d.callsign, o.callsign);
          if (!known) {
            strcpy(hex, o.hex);
            strcpy(callsign, o.callsign);
          }
        }
        xSemaphoreGive(modelMutex);
      }
      if (hex[0]) {
        radar::Detail d;
        lookupFailed = !radar::fetchDetail(settings.lookupUrl, hex, callsign, d);
        lookupFailMs = millis();
        Serial.printf("lookup %s %s: %s\n", hex, callsign, lookupFailed ? "failed" : "ok");
        if (!lookupFailed && xSemaphoreTake(modelMutex, portMAX_DELAY) == pdTRUE) {
          details[detailNext] = d;
          detailNext = (detailNext + 1) % (sizeof(details) / sizeof(details[0]));
          xSemaphoreGive(modelMutex);
        }
      }
    }

    // Weather uses the receiver location, so it waits for receiver.json.
    if (wxReset) {  // units may have changed: drop the old reading
      wxReset = false;
      wxTried = false;
      if (xSemaphoreTake(modelMutex, portMAX_DELAY) == pdTRUE) {
        haveWeather = false;
        xSemaphoreGive(modelMutex);
      }
    }
    if (settings.weatherEnabled && centerDone &&
        (!wxTried || millis() - lastWxTry >= wxWait)) {
      wxTried = true;
      lastWxTry = millis();
      wx::Weather w;
      const bool ok = radar::fetchWeather(center, settings.metricUnits, w);
      wxWait = ok ? WX_PERIOD_MS : WX_RETRY_MS;
      if (ok) Serial.printf("weather: updated, code %d, %.1f\n", w.code, w.temp);
      else Serial.println(F("weather: fetch failed"));
      if (ok && xSemaphoreTake(modelMutex, portMAX_DELAY) == pdTRUE) {
        weather = w;
        haveWeather = true;
        weatherMs = millis();
        xSemaphoreGive(modelMutex);
      }
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.println(F("CYD Radar boot"));

  radar::loadSettings(settings);  // load first so rotation applies to display init
  Serial.println(settings.weatherEnabled ? F("weather: enabled") : F("weather: disabled"));
  applyZone();

  // tft.init() drives the backlight (TFT_BL / TFT_BACKLIGHT_ON) and configures
  // the panel. Landscape 320x240; flip180 uses rotation 3 (180 degrees).
  tft.init();
  tft.setRotation(settings.flip180 ? 3 : 1);
  tft.fillScreen(TFT_BLACK);
  renderer.begin();
  renderer.setTheme(settings.theme, settings.altColors);

  pinMode(BOOT_PIN, INPUT_PULLUP);

  if (settings.touchEnabled) touch.begin();
  if (!radar::validSettings(settings)) {
    renderer.message("SETUP", "Join Wi-Fi:", "CYD-Radar-Setup", "then open a browser");
    radar::Settings out;
    radar::runProvisioning(out, settings);
    // Saved, or timed out with nothing saved: restart. With no settings that
    // reopens setup, so the screen never asks to join a network that is gone.
    ESP.restart();
  }

  renderer.message("CYD RADAR", "Connecting to Wi-Fi", settings.ssid, "");
  WiFi.mode(WIFI_STA);
  WiFi.begin(settings.ssid, settings.pass);

  modelMutex = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(networkTask, "net", 8192, nullptr, 1, &netTaskHandle, 0);
}

void loop() {
  const uint32_t now = millis();

  // BOOT button: short press cycles range, long press re-provisions.
  static bool pressed = false;
  static uint32_t pressStart = 0;
  const bool btn = digitalRead(BOOT_PIN) == LOW;
  if (!pressed && btn) {
    pressed = true;
    pressStart = now;
  } else if (pressed && !btn) {
    pressed = false;
    const uint32_t dur = now - pressStart;
    if (dur >= LONG_PRESS_MS) {
      enterProvisioning();
      return;
    } else if (dur >= SHORT_PRESS_MS) {
      cycleRange(now);
    }
  }
  if (rangeDirty && now - rangeChangedMs >= RANGE_SAVE_MS) {
    rangeDirty = false;
    radar::saveSettings(settings);
  }

  // Settings page on the home network, started once Wi-Fi is up.
  static bool webUp = false;
  if (!webUp && WiFi.status() == WL_CONNECTED) {
    webUp = true;
    radar::beginConfigServer(settings);
    renderer.setFooter(WiFi.localIP().toString().c_str());
    Serial.print(F("settings page: http://"));
    Serial.println(WiFi.localIP());
  }
  if (webUp) switch (radar::pollConfigServer()) {
    case radar::ConfigChange::Restart:
      delay(300);  // let the reply go out
      ESP.restart();
      break;
    case radar::ConfigChange::Applied:
      renderer.setTheme(settings.theme, settings.altColors);
      applyZone();
      wxReset = true;
      break;
    case radar::ConfigChange::None:
      break;
  }

  static uint32_t lastDraw = 0;
  if (now - lastDraw >= FRAME_MS) {
    lastDraw = now;
    if (settings.touchEnabled) pollTouch(now);
    const bool wifiOk = WiFi.status() == WL_CONNECTED;
    if (modelMutex && xSemaphoreTake(modelMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      // A chosen time zone wins. Otherwise the weather data's offset (which
      // follows daylight saving), or the fixed offset until weather arrives.
      const int offset = settings.zone ? radar::localOffsetMinutes(model.nowEpoch(now))
                         : haveWeather ? weather.utcOffsetSeconds / 60
                                       : settings.utcOffsetMinutes;
      const bool wxCurrent = haveWeather && now - weatherMs < WX_MAX_AGE_MS;
      renderer.draw(model, settings.range, now, wifiOk, settings.touchEnabled,
                    offset, wxCurrent ? &weather : nullptr,
                    settings.weatherEnabled, settings.metricUnits,
                    rangeChanged && now - rangeChangedMs < RANGE_SHOW_MS,
                    settings.detailMiles * NM_PER_MILE, details,
                    sizeof(details) / sizeof(details[0]));
      xSemaphoreGive(modelMutex);
    }
  }
  delay(2);
}
