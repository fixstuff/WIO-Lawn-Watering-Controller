# WIO Lawn Watering Controller

An 8-zone lawn irrigation controller for the Seeed WIO Terminal.

## Features

- 8 independent watering zones with configurable schedules
- Per-zone start time and duration settings
- Daily scheduling with automatic reset at midnight
- Manual override mode for testing
- Real-time clock with battery backup (SAMD51 internal RTC)
- TFT display with intuitive button/joystick navigation

## Hardware

- **Seeed WIO Terminal** (SAMD51-based)
- **PCF8574 I2C GPIO expander** at address 0x24
- **8-channel relay board** (active-low)

## Controls

### Main Screen
- **A**: Edit zone on/off
- **B**: Set clock
- **C**: Manual mode

### Navigation
- **5-way joystick**: UP/DOWN to select, LEFT/RIGHT to adjust values

## Building

Requires [PlatformIO](https://platformio.org/).

```bash
pio run              # Build
pio run -t upload    # Upload to device
pio device monitor   # Serial monitor (115200 baud)
```

## License

MIT License - See [LICENSE](LICENSE) for details.

## Author

James Belcher
