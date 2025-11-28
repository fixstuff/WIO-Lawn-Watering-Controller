# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build Commands

This is a PlatformIO project for the Seeed WIO Terminal:

```bash
# Build the project
pio run

# Upload to device
pio run --target upload

# Clean build
pio run --target clean

# Monitor serial output (115200 baud)
pio device monitor --baud 115200
```

## Project Overview

Lawn watering controller for the Seeed WIO Terminal (SAMD51-based) that manages 8 irrigation zones via an I2C relay expander (PCF8574 at address 0x24).

## Architecture

**Single-file application** (`src/main.cpp`) with state machine architecture:

- **System Modes**: `IDLE`, `RUNNING`, `EDIT_MODE`, `EDIT_TIME_MODE`, `MANUAL_MODE`, `SET_CLOCK_MODE`
- **Zone struct**: Each of 8 zones has enable state, start time, duration, active status, and daily run tracking
- **Relay control**: Active-low outputs via I2C PCF8574 expander (0xFF = all off)

**Hardware interfaces**:
- TFT display (TFT_eSPI library, rotation 3)
- RTC (SAMD51 internal RTC via Seeed Arduino RTC library)
- 3 top buttons (WIO_KEY_A/B/C) + 5-way joystick for navigation
- I2C relay board for zone control

**Key functions**:
- `checkScheduledZones()`: Triggers zones at their scheduled start times
- `updateRelays()`: Writes relay state to PCF8574 based on mode
- `draw*Screen()` / `update*List()`: Full redraws vs. partial updates for each UI mode

## Button Mapping

Main screen: A=Edit, B=SetTime, C=Manual
Navigation: 5-way joystick (UP/DOWN/LEFT/RIGHT/PRESS)
