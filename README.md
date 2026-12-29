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
Until it is paired, it starts off, to save power; the button can still turn it on.
On first boot the brightness is full for RGB (white) and PWM.

A new pairing resets the light: off, white (RGB), and at full brightness with the
default fade time (RGB and PWM). Sharing a paired light with another controller doesn't.

### Fade time

RGB and PWM lights fade when they are turned on or off, over 0.5 seconds by
default (`DEFAULT_FADE_TIME` in `platformio.ini`, in tenths of a second).
Only the light itself fades: controllers see the new state at once, and it is
saved at once. Turning the light on or off again during a fade, from a controller
or with the button, turns the fade around. On/off lights can't fade.

The fade time is Matter's standard `OnOffTransitionTime` attribute, in tenths of
a second; 0 turns fading off. A controller can change it, and the light saves
it. Home Assistant shows it as "On/Off transition time" on the device page.
Apple Home has no setting for it, but the light fades there too.

Changing the brightness only uses the fade time if the controller doesn't send
its own.

## Requirements

- [PlatformIO](https://platformio.org/), either the CLI or the VS Code extension
- A Waveshare ESP32-S3-Zero, connected over USB-C
- A Matter controller, for example Apple Home with a home hub (HomePod or
  Apple TV), or Home Assistant with the Matter integration

## Build environments

`platformio.ini` has two build environments, both for the Waveshare ESP32-S3-Zero:

| Environment                             | Driver | Matter device  | Light pin                   | Button |
| --------------------------------------- | ------ | -------------- | --------------------------- | ------ |
| `matter_light_controller_pwm` (default) | PWM    | Dimmable light | GPIO2 (`GP2`)               | BOOT   |
| `matter_light_controller_rgb`           | RGB    | Color light    | Onboard LED (`RGB_BUILTIN`) | BOOT   |

The onboard LED takes its colors in GRB order, so the RGB environment also sets
`LIGHT_RGB_ORDER=LED_COLOR_ORDER_GRB`.

Each environment sets the light with two build flags:

- `LIGHT_DRIVER_RGB`, `LIGHT_DRIVER_PWM` or `LIGHT_DRIVER_ONOFF` chooses the
  driver: a Matter color light, dimmable light or on/off light.
- `LIGHT_LED_PIN` sets the pin the driver uses.

The RGB environment gets them from the `[rgb]` section. No environment uses the
on/off light yet; to build one, add an environment with `${onoff.build_flags}`.
The pin can only drive a logic-level signal, so a real lamp or LED strip needs
a driver, such as a MOSFET, between the pin and the light.

Each environment also sets the board's status LED (see
[Status LED](#status-led)): `STATUS_LED_PIN`, and `STATUS_LED_RGB_ORDER` if its
color order isn't GRB.

The board uses its own partition table, `partitions.csv`: two 1.9375 MB app
partitions, so the firmware can be updated over WiFi (see below). Matter, WiFi,
Bluetooth and HTTPS don't fit the default 1.3 MB app partitions. The firmware
file is about 2.0 million bytes (99% of a partition, about 11 KB free for RGB).

Every build prints how much of the partition the firmware file takes, and fails
if it doesn't fit. PlatformIO's own "Flash" percentage is lower, because it
leaves out about 113 KB of C++ exception data.

## Pairing with Matter

When the light isn't paired, it logs a manual pairing code and a link to a QR
code, and repeats them every 10 seconds. Releases built on GitHub don't log
anything, but the codes below work for every board:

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

**Sharing a paired light** with another Home or app works the same way: use the
new code the Home app shows each time you turn on pairing mode. The code in the
log only works while the light isn't paired. Pairing mode ends by itself after a
few minutes; until then the status LED blinks blue. The other phone or controller
must be on the same network as the light.

The light shows up as "DimmableLight" (`DEVICE_NAME` in `src/main.cpp`), with
"ML-Consulting" as manufacturer (`VENDOR_NAME`).
Changing the name in the firmware doesn't rename a light that is already
paired; rename it in the controller's app instead.

The pairing code is the Matter SDK's default test code, the same on every
board. That's fine for development, but a product needs its own codes.

### Button

A push button controls the light:

- **Click:** toggle the light on or off.
- **Double click:** full brightness, also when the light is off.
- **Hold:** dim the light until you let go, over 6 seconds for the whole range.
  Each hold goes the other way. At the bottom the light turns off; a click then
  brings back the brightness from before the hold. If the light is off, it starts
  dim and goes up.
- **Hold 10 seconds:** remove the light from all controllers. It restarts and
  can be paired again.

A click takes effect after 0.35 seconds, as the light first waits for a possible
second one. On/off lights can't dim; a double click turns them on.

`BUTTON_PIN` in the environment sets the button's pin: the board's own BOOT button
(`BOOT_PIN`) in both environments. To use an external button, wire a normally open
push button between a free pin and GND, without a resistor, and set `BUTTON_PIN` to
that pin. It must be one of GPIO0-21 to wake the board from sleep, and not the
light's pin.

### Sleep mode

A board that isn't paired goes to deep sleep after 5 minutes, with the light
and the status LED off. Press the button to wake it up: it restarts and can be
paired again. It stays awake while a phone is connected or pairing.

A paired board sleeps only without WiFi. When the status LED has blinked red
for 30 seconds, the board sleeps for 2 minutes, then wakes up and tries again,
until WiFi is back. The button wakes it up sooner. The light is off during
sleep. After a timed wakeup it stays off until WiFi is back or you click the
button, so it doesn't go on and off during an outage.

USB is off during deep sleep, so the serial port disappears. Press the button before
uploading or opening the monitor.

### Identify

When a controller asks the light to identify itself (in Apple Home, **Identify
Accessory** in the light's settings), the light blinks: white on the RGB LED,
full brightness on PWM, simply on and off for the on/off light. Afterwards it goes back to its normal state.

## WiFi

Matter owns the WiFi connection: it gets the network during pairing and
reconnects by itself. The firmware logs the Matter state as it changes
(paired, WiFi connected, controller connected).

## Build and flash

Build the firmware:

```bash
pio run
```

Flash the board and open the serial monitor (115200 baud):

```bash
pio run -t upload -t monitor
```

`pio run` builds only the default environment. Name the other with `-e`, for
example `pio run -e matter_light_controller_rgb`.

At startup the firmware logs its version and the driver and pin it uses, then the Matter
state. Each line starts with a log prefix (level, file and line), then the
message, for example:

```
DimmableLight v1.2.0 started (PWM driver, pin 2)
```

The log level is set with `custom_debug_level` in `platformio.ini`. It only applies
to this project's own code; the Arduino core's log is off, as it doesn't fit.

Releases built on GitHub have no log at all (level 0). To build one like that
yourself, set the `DEBUG_LEVEL` environment variable:

```bash
DEBUG_LEVEL=0 pio run
```

The temperature inside the chip is logged once a minute, at log level 3 (info)
or higher. Up to about 70 °C is nothing to worry about.

The onboard LED is reported as pin 70, a virtual pin number (GPIO count + 21)
that the Arduino core uses for the WS2812 LED.

If the upload can't find the board, hold the BOOT button while you plug it in
to put it in download mode.

## Status LED

An RGB (WS2812) LED shows what the device is doing. It is off when everything
works.

| LED                         | Meaning                                                               |
| --------------------------- | --------------------------------------------------------------------- |
| Off                         | Running normally, or in sleep mode                                    |
| Blue, blinking              | Pairing mode: not paired, or turned on in an app to share the light   |
| Blue, blinking fast         | Pairing in progress                                                   |
| Red, blinking fast (5 s)    | Pairing failed                                                        |
| Green, blinking fast        | Paired, connecting to the network                                     |
| Red, blinking               | Paired, but no WiFi connection for 15 s                               |
| Red, steady                 | Matter didn't start                                                   |
| Yellow, blinking            | On WiFi, but no IPv4 address for 15 s                                 |
| Purple, steady              | Installing an update                                                  |
| Purple, blinking (1 min)    | The update failed                                                     |
| White, steady (1 s)         | Restarted after a crash, watchdog reset or power dip                  |

The status LED may be the same LED as the light, as in
`matter_light_controller_rgb`. A status then covers the light, and the light comes
back when the status clears. The light still follows its controllers meanwhile,
but you can't see it, so without WiFi the LED blinks red instead of lighting
up.

## Updating over WiFi (OTA)

Changing the partition table always needs USB, so the first flash with OTA
support has to be over USB. After that, release builds update themselves.

Release builds check this repo's GitHub releases once WiFi is up and then once
a day. When a newer release exists, the board downloads the firmware for its
own light type over HTTPS, installs it in the other app partition and
restarts. The saved light state is restored afterwards.

To publish a release, push a version tag:

```bash
git tag v1.2.0
git push origin v1.2.0
```

The `Release` GitHub Actions workflow (`.github/workflows/release.yml`) then
builds every environment in `platformio.ini` and creates a release with
`version.txt` and one `DimmableLight-<environment>.bin` per environment, such
as `DimmableLight-matter_light_controller_pwm.bin`. Each board downloads the file
for the environment it was built with. A new environment is released
automatically; renaming one stops the boards built with the old name from
finding updates.

The firmware version comes from `git describe` at build time and is logged at
startup, except in releases. Only a build of an exact tag (`v1.2.0`) updates itself; a development
build (such as `v1.2.0-3-gabc1234-dirty`) never checks, so firmware you flash
while working on it isn't replaced. To go back to automatic updates, flash a
release build.

New firmware has to prove itself: it is only marked as good once it is on
WiFi. If it crashes or restarts before that, the board goes back to the
previous firmware.

The repo must be public, so the board can download releases without logging
in.

## Project layout

- `platformio.ini`: board definition and build environments
- `src/main.cpp`: the firmware: Matter status and the button
- `include/LightDriver.h`, `src/LightDriver.cpp`: the abstract base class of
  the drivers, including the Identify blink
- `include/RgbDriver.h`, `src/RgbDriver.cpp`: the RGB LED as a Matter color
  light, compiled only with `LIGHT_DRIVER_RGB`
- `include/PwmDriver.h`, `src/PwmDriver.cpp`: a PWM light as a Matter dimmable
  light, compiled only with `LIGHT_DRIVER_PWM`
- `include/OnOffDriver.h`, `src/OnOffDriver.cpp`: a GPIO as a Matter on/off
  light, compiled only with `LIGHT_DRIVER_ONOFF`
- `partitions.csv`: the flash layout, with two app partitions for OTA
- `include/ReleaseUpdate.h`, `src/ReleaseUpdate.cpp`: updates pulled from
  GitHub releases, and confirming new firmware
- `include/StatusLed.h`, `src/StatusLed.cpp`: the status LED's colors and
  blinking; `src/main.cpp` decides which status to show
- `include/DeepSleep.h`, `src/DeepSleep.cpp`: deep sleep, with wakeup on the
  button or after a set time
- `include/HoldTimer.h`, `src/HoldTimer.cpp`: measures how long a condition has
  held, such as WiFi being down
- `include/GitHubCertificates.h`: root certificates for checking GitHub's servers
- `include/Version.h`, `src/Version.cpp`: parses and compares release
  versions (`v1.2.0`)
- `scripts/firmware_version.py`: sets the firmware version from git
- `scripts/debug_level.py`: sets the log level of the project's own code
- `scripts/check_firmware_size.py`: fails the build if the firmware file is too
  big for its partition
- `.github/workflows/release.yml`: builds and publishes a release for a tag
- `lib/`, `test/`: PlatformIO's standard folders, empty for now

The drivers derive from `LightDriver`, which holds what they share: the pin,
the state saved in flash, switching the light on, off or toggling it through
Matter, fading, restoring it at startup, resetting it on a new pairing, and the
Identify blink. Each driver adds its
Matter light type and how it drives the hardware. `main.cpp` creates the driver the env selects and then uses it only
through `LightDriver`.

## License

MIT. See [LICENSE](LICENSE).
