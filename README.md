# RP2040 Pocket Console 🎮

A tiny handheld game console built on perfboard around a **Waveshare RP2040-Zero**, a **1.3" 128×64 OLED**, and a 4-button D-pad. It runs on a single-cell LiPo battery with USB-C charging. It ships with **Galaksi Savunması** (*Galaxy Defense*), a vertical-scrolling space shooter written in MicroPython.

![Console running Galaksi Savunması](docs/console.jpg)

## Features

- **Custom SH1106 display driver** written on top of MicroPython `framebuf`, with no external libraries. It does page-by-page I²C transfers at 400 kHz and supports a configurable column offset.
- **Fixed-timestep game loop** (~30 FPS) that uses `ticks_ms` / `ticks_diff` so it stays correct when the timer wraps around.
- **Game systems:**
  - Two enemy types: falling meteors, and fighters that weave and shoot back.
  - Hit-box collision detection.
  - Explosion animations and a parallax star field.
  - Invulnerability frames after taking a hit.
  - A screen-clearing bomb that recharges as you score.
  - Difficulty that ramps up over time.
- **Persistent high score** saved to the board's flash filesystem.
- **Edge-detected input** with internal pull-ups, so no external resistors are needed.
- **Battery-powered design:** LiPo → TP4056 charger/protection → power switch → Schottky diode → on-board 3.3 V LDO.

## Hardware

| Part | Notes |
|---|---|
| Waveshare RP2040-Zero | Dual-core Cortex-M0+ @ 133 MHz, 2 MB flash |
| 1.3" OLED, 128×64, I²C | SH1106 controller |
| 4× 12 mm tactile switches | D-pad |
| 3.7 V 590 mAh LiPo (PX523040) | Has its own protection circuit (PCM) |
| TP4056 module (HW-373) | USB-C charging + battery protection |
| Slide switch, 1N5817 Schottky diode | Power on/off; the diode stops USB 5 V from back-feeding into the battery |
| Perfboard 7×9 cm | — |

### Wiring

| From | To (RP2040-Zero) |
|---|---|
| OLED VCC / GND | 3V3 / GND |
| OLED SDA / SCL | GP4 / GP5 (I2C0) |
| Up / Down / Left / Right | GP6 / GP7 / GP8 / GP9 → other leg to GND |
| TP4056 OUT+ | switch → 1N5817 → 5V pin |
| TP4056 OUT− | GND |

> Tactile switches have two pairs of legs that are permanently connected inside. Wire each button across **diagonal** legs; otherwise the input reads as permanently pressed.

## Controls

| Button | Action |
|---|---|
| ◀ ▶ | Move ship (hold) |
| ▲ | Fire (hold for auto-fire) |
| ▼ | Bomb (clears the screen; +1 every 25 points, max 3) |

## Getting started (MicroPython / Thonny)

1. Hold **BOOT** while plugging in USB, then flash MicroPython. In Thonny: *Tools → Options → Interpreter → MicroPython (Raspberry Pi Pico) → Install or update MicroPython*.
2. Open `firmware/main.py` and save it to the board as **`main.py`**. The game then starts automatically on power-up.
3. If the image is shifted by 2 px, set `COL_OFFSET = 0`. Button pins are set at the top of the file.

`tools/pin_test.py` prints which GPIOs are pulled to GND. It's useful for checking button wiring.

An Arduino (C++/U8g2) port of the same game is in `firmware/galaksi_arduino.ino`.

## Project structure

```
firmware/
  main.py                 # MicroPython game + SH1106 driver
  galaksi_arduino.ino     # Arduino/U8g2 version
tools/
  pin_test.py             # GPIO / button wiring test
docs/
  console.jpg
```

## Roadmap

- [ ] Passive buzzer for sound effects
- [ ] A/B buttons and a game-select menu
- [ ] Battery voltage indicator (ADC + voltage divider)
- [ ] 3D-printed enclosure

## License

MIT © Orhan Ertuğrul Öztürk
