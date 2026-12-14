# DimmableLightController

ESP32 project for controlling a dimmable light. It runs on a
[Waveshare ESP32-S3-Zero](https://www.waveshare.com/wiki/ESP32-S3-Zero) and is
built with PlatformIO and the Arduino framework.

The firmware currently runs a demo: it fades the light up and down, about
4 seconds per cycle. It can drive two kinds of light, chosen when you build:

- **RGB**: the board's onboard WS2812 RGB LED on GPIO21. The light also cycles
  through the color wheel while it fades.
- **PWM**: a single-color light on a GPIO, dimmed with the ESP32's LEDC PWM
  (5 kHz, 10-bit).

## Requirements

- [PlatformIO](https://platformio.org/), either the CLI or the VS Code extension
- A Waveshare ESP32-S3-Zero, connected over USB-C

## Build environments

`platformio.ini` defines the board once, in the `[waveshare_esp32_s3_zero]`
section, and two build environments that extend it:

| Environment                   | Driver | Pin                       |
| ----------------------------- | ------ | ------------------------- |
| `waveshare_esp32_s3_zero_rgb` | RGB    | Onboard LED (`RGB_BUILTIN`) |
| `waveshare_esp32_s3_zero_pwm` | PWM    | GPIO1                     |

The RGB environment is the default.

Each environment sets two build flags:

- `LIGHT_DRIVER_RGB` or `LIGHT_DRIVER_PWM` chooses the driver.
- `LIGHT_LED_PIN` sets the pin the driver uses.

To dim a light on another GPIO, change `LIGHT_LED_PIN` in the PWM environment.
The pin can only drive a logic-level signal, so a real lamp or LED strip needs
a driver, such as a MOSFET, between the pin and the light.

## Build and flash

Build the default (RGB) environment:

```bash
pio run
```

Build both environments:

```bash
pio run -e waveshare_esp32_s3_zero_rgb -e waveshare_esp32_s3_zero_pwm
```

Flash the board and open the serial monitor (115200 baud):

```bash
pio run -e waveshare_esp32_s3_zero_rgb -t upload -t monitor
```

At startup the firmware prints the driver and pin it uses, for example:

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
- `src/main.cpp`: the firmware, with both drivers
- `include/`, `lib/`, `test/`: PlatformIO's standard folders, empty for now

## License

MIT. See [LICENSE](LICENSE).
