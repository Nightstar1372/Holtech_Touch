# Holtek BS66F360C – Touch Key Implementation

## Overview

This project demonstrates touch key implementation and diagnostic testing using the **Holtek BS66F360C microcontroller**.

The firmware configures the built-in Touch Key module, performs touch signal acquisition, calibrates the baseline value, and detects touch events using an adaptive threshold.

The project also includes LED-based diagnostics to indicate initialization status, calibration completion, touch detection, and scanning errors.

## Hardware Configuration

| Component | Configuration |
|---|---|
| Microcontroller | Holtek BS66F360C |
| Touch Key Input | KEY1 – PB4 |
| LED Output | PA6 |
| LED Logic | Active HIGH |
| System Clock | Internal HIRC, 16 MHz (intended configuration) |
| Development Environment | HT-IDE3000 |
| Programming Language | C |

## Main Features

- Configuration of the built-in Touch Key module.
- Touch signal acquisition and scanning.
- Automatic baseline calibration at startup.
- Adaptive touch detection threshold.
- Touch press and release detection.
- Baseline tracking to compensate for signal drift.
- LED-based diagnostic and debugging system.
- Watchdog timer servicing during scanning and delays.

## Operation Sequence

The firmware follows five main steps:

### Step 1 – LED Test
Three slow LED blinks indicate that the MCU, system clock, and LED output are working.

### Step 2 – Touch Scan Test
The firmware performs initial touch scans to verify that the Touch Key module is operating correctly.

Error indications:

| LED Blinks | Error Description |
|---|---|
| 2 | Touch scan timeout |
| 3 | C/F counter overflow |
| 4 | Touch count equals zero; key oscillator may not be running |

### Step 3 – Baseline Calibration
The firmware collects eight samples and calculates the average baseline value.

One long LED blink indicates that calibration is complete.

### Step 4 – Touch Detection
The firmware continuously reads touch samples and compares them with the calibrated baseline.

The touch threshold is calculated dynamically:

`Touch Threshold = Baseline / 32`

A minimum threshold is also applied to prevent excessively small detection values.

The LED toggles whenever a new touch event is detected.

### Step 5 – Touch Release and Baseline Tracking
The firmware detects touch release using a lower release threshold and consecutive scan confirmation.

Baseline tracking compensates for gradual changes in the touch signal.

## Technical Parameters

| Parameter | Value |
|---|---|
| Scans per sample | 4 |
| Calibration samples | 8 |
| Touch sensitivity shift | 5 |
| Minimum touch threshold | 4 |
| Release threshold | 50% of touch threshold |
| Release confirmation | 5 consecutive scans |
| Baseline tracking | Enabled |

## Source Code

The main firmware is provided in:

`main.c`

## Development Status

Touch Key initialization, signal scanning, baseline calibration, and touch detection are implemented.

## Author

Electrical Engineer – Power Electronics and Embedded Systems
