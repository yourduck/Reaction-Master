# Reaction Master

> An Arduino-based multiplayer reaction game featuring four game modes, interactive displays, sound effects, persistent high scores, and a custom 3D-printed enclosure.

![Banner](Documentation/images/banner.jpeg)

## About

Reaction Master is an Arduino Uno R3-based multiplayer gaming project developed for the **Wameedh SC Arduino BootCamp Workshop Project Exhibition (Project 09)**.

Designed for 1 to 4 players, the game features four different challenges testing reaction speed, timing accuracy, visual attention, and survival skills. It combines interactive hardware, LCD and OLED displays, sound effects, and EEPROM-based record storage to create an engaging gaming experience.

## Game Modes

| Mode | Name | Description |
|:---:|---|---|
| P1 | Reaction Speed | React as quickly as possible when the green light appears. |
| P2 | Hidden Time | Estimate when the target time has passed and press your button. |
| P3 | Trap Mode | Distinguish fake countdown sounds from the actual GO signal. |
| P4 | Survival | The slowest player is eliminated each round. The last player remaining wins. |

## How to Play

1. Press START to begin.
2. Follow the countdown and instructions displayed on the screens.
3. Play according to the selected game mode.
4. Avoid false starts: pressing before the GO signal results in losing the round.
5. Compete for the best score and exhibition records!

## Features

- **1–4 Player Support:** Multiplayer gameplay with individual player buttons.
- **Four Game Modes:** Reaction Speed, Hidden Time, Trap Mode, and Survival.
- **False Start Detection:** Early button presses trigger a penalty.
- **Dual Displays:** LCD 16×2 I2C and OLED SSD1306 interfaces.
- **Sound Effects:** Countdown beeps, start jingles, victory sounds, record tunes, and penalty sounds.
- **Persistent Records:** Exhibition records saved in EEPROM and retained after power-off.
- **Idle Mode:** After 20 seconds of inactivity, the displays and LEDs invite people to play.
- **Accurate Timing:** Approximately 1 ms reaction-time measurement.
- **Record Reset:** Hold START while powering on to erase saved records.

## Components

| Component | Quantity | Notes |
|---|:---:|---|
| Arduino Uno R3 | 1 | Main controller |
| Push buttons | 5 | 4 player buttons + START/RESET |
| Red LEDs | 3 | Player indicators |
| Green LED | 1 | GO signal |
| 220 Ω resistors | 4 | LED current limiting |
| Buzzer | 1 | Audio feedback |
| LCD 16×2 | 1 | I2C, address 0x27 |
| OLED SSD1306 | 1 | I2C, address 0x3C |

## Circuit Diagram

![Circuit](hardware/circuit/schematic.png)

## Simulation

![Simulation](docs/images/simulation-diagram.png)

▶ [Run the simulation on Wokwi](https://wokwi.com/projects/482865681636497409)

## 3D Model

![3D Model](docs/images/case-render.png)

3D model files: [`hardware/3d-model/`](hardware/3d-model/)

**Printing specifications:**
- Material: PLA
- Layer height: 0.2 mm
- Infill: 20%
- Supports: Not required

## Code

Source code: [`src/reaction_game.ino`](src/reaction_game.ino)

**Required libraries:**
- LiquidCrystal_I2C
- Adafruit GFX Library
- Adafruit SSD1306

**Getting started:**

1. Install the required libraries through the Arduino IDE Library Manager.
2. Open `reaction_game.ino`.
3. Select **Arduino Uno R3** as your board.
4. Connect your Arduino and upload the sketch.

## Pin Configuration

| Component | Arduino Pin |
|---|---|
| Player 1 Button | D2 |
| Player 2 Button | D3 |
| Player 3 Button | D4 |
| Player 4 Button | D5 |
| START/RESET Button | D6 |
| Buzzer | D7 |
| Red LEDs | D8, D9, D10 |
| Green LED | D11 |
| I2C SDA | A4 |
| I2C SCL | A5 |

## Full Documentation

📄 [Read the Project Documentation](docs/documentation.pdf)

## Team

- Name ([@github-username](https://github.com/username))

## License

This project is licensed under the **GNU General Public License v3.0 (GPL-3.0)**.

You are free to use, study, modify, and redistribute this software under the terms of the license.

See the [LICENSE](LICENSE) file for the complete license text.

---

*Developed as part of the Wameedh Arduino BootCamp Project Exhibition.*
