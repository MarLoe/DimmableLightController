# DimmableLightController

ESP32 project for controlling a dimmable light. It runs on a
[Waveshare ESP32-S3-Zero](https://www.waveshare.com/wiki/ESP32-S3-Zero) and is
built with PlatformIO and the Arduino framework.

The light is a [Matter](https://csa-iot.org/all-solutions/matter/) accessory
over WiFi, so Apple Home, Home Assistant and other Matter controllers can
switch and dim it. It can drive three kinds of light, chosen when you build:

- **RGB**: the board's onboard WS2812 RGB LED on GPIO21, as a Matter color
  light (on/off, brightness and color).
- **PWM**: a single-color light on a GPIO, dimmed with the ESP32's LEDC PWM
  (5 kHz, 10-bit), as a Matter dimmable light (on/off and brightness).
- **On/off**: a light on a GPIO that is only switched on or off (HIGH is on),
  as a Matter on/off light.

The light remembers its last state in flash and restores it after a power cut.
On first boot it is on, at half brightness for RGB (white) and PWM.

## Requirements

- [PlatformIO](https://platformio.org/), either the CLI or the VS Code extension
- A Waveshare ESP32-S3-Zero, connected over USB-C
- A Matter controller, for example Apple Home with a home hub (HomePod or
  Apple TV), or Home Assistant with the Matter integration

## Build environments

`platformio.ini` defines the board once, in the `[waveshare_esp32_s3_zero]`
section, and three build environments that extend it:

| Environment                     | Driver | Matter device  | Pin                         |
| ------------------------------- | ------ | -------------- | --------------------------- |
| `waveshare_esp32_s3_zero_rgb`   | RGB    | Color light    | Onboard LED (`RGB_BUILTIN`) |
| `waveshare_esp32_s3_zero_pwm`   | PWM    | Dimmable light | GPIO1                       |
| `waveshare_esp32_s3_zero_onoff` | On/off | On/off light   | GPIO1                       |

The RGB environment is the default.

Each environment sets two build flags:

- `LIGHT_DRIVER_RGB`, `LIGHT_DRIVER_PWM` or `LIGHT_DRIVER_ONOFF` chooses the
  driver.
- `LIGHT_LED_PIN` sets the pin the driver uses.

To use another GPIO, change `LIGHT_LED_PIN` in the PWM or on/off environment.
The pin can only drive a logic-level signal, so a real lamp or LED strip needs
a driver, such as a MOSFET, between the pin and the light.

The board uses the `huge_app.csv` partition table (3 MB app, no OTA updates),
because Matter, WiFi and Bluetooth don't fit the default 1.3 MB app partition.

## Pairing with Matter

When the light isn't paired, it logs a manual pairing code and a link to a QR
code, and repeats them every minute:

```
Matter: not paired. Manual pairing code: 34970112332
Matter: QR code: https://project-chip.github.io/connectedhomeip/qrcode.html?data=...
```

**Apple Home:** open the QR code link, then in the Home app choose
**Add Accessory** and scan it, or enter the manual pairing code. Apple Home
warns that the accessory isn't certified; continue anyway. Your phone sends
the WiFi network to the light over Bluetooth.

**Home Assistant:** after pairing in Apple Home, open the light's settings in
the Home app, choose **Turn On Pairing Mode**, and add the code it shows in
Home Assistant's Matter integration. Both then control the light at the same
time.

The light shows up as "DimmableLight" (`DEVICE_NAME` in `src/main.cpp`), with
"ML-Consulting" as manufacturer (`VENDOR_NAME`).
Changing the name in the firmware doesn't rename a light that is already
paired; rename it in the controller's app instead.

The pairing code is the Matter SDK's default test code, the same on every
board. That's fine for development, but a product needs its own codes.

### BOOT button

- **Click:** toggle the light on or off.
- **Hold 5 seconds:** remove the light from all controllers. It restarts and
  can be paired again.

### Identify

When a controller asks the light to identify itself (in Apple Home, **Identify
Accessory** in the light's settings), the light blinks: white on the RGB LED,
full brightness on PWM, simply on and off for the on/off light. Afterwards it goes back to its normal state.

## WiFi

Matter owns the WiFi connection: it gets the network during pairing and
reconnects by itself. The firmware logs the Matter state as it changes
(paired, WiFi connected, controller connected).

## Build and flash

Build the default (RGB) environment:

```bash
pio run
```

Build all environments (`pio run` alone builds only the default):

```bash
pio run -e waveshare_esp32_s3_zero_rgb -e waveshare_esp32_s3_zero_pwm -e waveshare_esp32_s3_zero_onoff
```

Flash the board and open the serial monitor (115200 baud):

```bash
pio run -e waveshare_esp32_s3_zero_rgb -t upload -t monitor
```

At startup the firmware logs the driver and pin it uses, then the Matter
state. Each line starts with a log prefix (level, file and line), then the
message, for example:

```
DimmableLight started (RGB driver, pin 70)
```

The log level is set with `CORE_DEBUG_LEVEL` in `platformio.ini`.

The onboard LED is reported as pin 70, a virtual pin number (GPIO count + 21)
that the Arduino core uses for the WS2812 LED.

If the upload can't find the board, hold the BOOT button while you plug it in
to put it in download mode.

## Project layout

- `platformio.ini`: board definition and build environments
- `src/main.cpp`: the firmware: Matter status and the BOOT button
- `include/LightDriver.h`, `src/LightDriver.cpp`: the abstract base class of
  the drivers, including the Identify blink
- `include/RgbDriver.h`, `src/RgbDriver.cpp`: the RGB LED as a Matter color
  light, compiled only with `LIGHT_DRIVER_RGB`
- `include/PwmDriver.h`, `src/PwmDriver.cpp`: a PWM light as a Matter dimmable
  light, compiled only with `LIGHT_DRIVER_PWM`
- `include/OnOffDriver.h`, `src/OnOffDriver.cpp`: a GPIO as a Matter on/off
  light, compiled only with `LIGHT_DRIVER_ONOFF`
- `lib/`, `test/`: PlatformIO's standard folders, empty for now

The drivers derive from `LightDriver`, which holds what they share: the pin,
the state saved in flash, switching the light on, off or toggling it through
Matter, restoring it at startup, and the Identify blink. Each driver adds its
Matter light type and how it drives the hardware. `main.cpp` creates the driver the env selects and then uses it only
through `LightDriver`.

## License

MIT. See [LICENSE](LICENSE).
