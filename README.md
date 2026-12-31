# RotoPD

PlatformIO project for controlling a **CentyLab RotoPD** (`AP33772S` USB-C PD 3.1 sink controller) from a **Seeed Studio XIAO ESP32-C3** over I2C.

## Hardware & Environment

- **MCU:** Seeed Studio XIAO ESP32-C3 (`board = seeed_xiao_esp32c3`, `framework = arduino`)
- **PD Controller:** AP33772S (I2C address `0x52`, connected via default `Wire`)
- **Global PlatformIO Libraries:**
  - `centylab/AP33772S` (`1.2.0`)
  - `robtillaart/INA238` (`0.1.3`)
  - `contrem/arduino-timer` (`3.0.1`)

## Important: Power-Up & Connection Sequence

Always follow this order when connecting the board:

1. **Unplug both** the PC USB and the PD charger so VBUS discharges to 0 V.
2. Connect the **USB-C PD power supply to RotoPD first** (wait ~1–2 s for PD negotiation).
3. Connect the **XIAO ESP32-C3 to the PC** last.

**Why this matters (`vSafe0V`):** If the XIAO is plugged into the PC first, 5 V from the PC back-powers VBUS to ~4.5 V (through a diode drop). Compliant USB-C PD chargers require VBUS < 0.8 V (`vSafe0V`) before enabling PD, so back-powering causes the charger not to negotiate and leaves the AP33772S in Legacy 5 V mode (`OPMODE`: `LGCYMOD=1, PDMOD=0`, empty `SRCPDO`).

## Serial Monitor & Commands

Configured in `platformio.ini`:
```ini
monitor_speed = 115200
monitor_echo = yes
monitor_filters = send_on_enter
```

> **XIAO ESP32-C3 USB CDC note:** The board uses native USB serial (`ARDUINO_USB_MODE=1`, `ARDUINO_USB_CDC_ON_BOOT=1`). `setup()` waits up to 5 seconds for the Serial Monitor to attach, and `loop()` buffers input until Enter (`\r` / `\n`) so multi-digit voltages work cleanly.

### Available Terminal Commands

| Command | Action |
| :--- | :--- |
| `<voltage>` (e.g. `5`, `9`, `12`, `15`, `20`, `28`, `36`, `48`) | Requests the matching Fixed SPR (`PDO 1–7`) or EPR (`PDO 8–13`) profile using its max advertised current; falls back to PPS/AVS if supported, then prints `Measured VBUS`, `VREQ`, and `MSGRLT` (`0 = BUSY/NONE`, `1 = SUCCESS`, `2 = INVALID`, `3 = FAILED/REJECTED`). |
| `p` | Re-reads and prints all advertised PDO / APDO profiles. |
| `v` | Prints current `VBUS` (mV), `I` (mA), and `Temp` (°C). |
| `on` / `off` | Enables or disables the RotoPD output MOSFET (`VOUT`). |

## USB-PD 3.1 Profile Slots (AP33772S)

The AP33772S supports up to **13 PDO slots** (`CMD_SRCPDO` `0x20`, 26 bytes):
- **SPR (5–20 V):** up to **7 slots** (`PDO 1–7`)
- **EPR (28–48 V):** up to **6 slots** (`PDO 8–13`)
- Standard **RotoPD** is rated up to **28 V / 140 W** (RotoPD Pro up to 48 V / 240 W).

## Tested Power Supplies & Findings

### Chicony 45W (`A16-045N1A`, Chromebook charger, integrated USB-C cable) — Working
- **LEDs:** `OUT` ON, `STAT` breathing at full brightness.
- **Registers:** `OPMODE (0x03) = 0x82` (`PDMOD=1, LGCYMOD=0`), `VBUS ≈ 4960 mV`.
- **Advertised profiles (4 SPR Fixed PDOs):**
  - `PDO1`: 5 V (3.00–3.24 A)
  - `PDO2`: 9 V (3.00–3.24 A)
  - `PDO3`: 15 V (3.00–3.24 A)
  - `PDO4`: 20 V (2.25–2.49 A)
- **Verified voltage switching (`MSGRLT: 1 (SUCCESS)` on all profiles):**
  - `5` → `VBUS: 5040 mV`, `VREQ: 5000 mV`
  - `9` → `VBUS: 9120 mV`, `VREQ: 9000 mV`
  - `15` → `VBUS: 15440 mV`, `VREQ: 15000 mV`
  - `20` → `VBUS: 20320 mV`, `VREQ: 20000 mV`

### Generic / Cheap Chinese PD Charger (5 SPR + 1 PPS) — Failed Dynamic Switching
- **Advertised profiles:** `5 V / 9 V / 12 V / 15 V / 20 V` (3 A) + `PPS 3.3–21 V` (3 A).
- **Result:** Fails to switch voltage on both Fixed and PPS requests—stays at `VBUS: 5200 mV`, `VREQ: 5000 mV`, `MSGRLT: 0 (BUSY/NONE)` (charger ignores mid-session PD `Request` messages after initial boot).

### KFD 140W (`A100C6-62368-PD140W` / `A100-PD140W`, integrated USB-C cable) — Hardware Incompatible
- **Symptom (even with XIAO completely disconnected from RotoPD):** `OUT` LED stays OFF, `STAT` LED dimly pulses.
- **Oscilloscope measurement on output:** `Vmax = 1.34 V`, period `1.5 s`, sharp rise followed by an RC capacitor discharge slope.
- **Root cause:** The KFD 140W trips its **5 V startup OCP / short-circuit hiccup protection** on RotoPD's input capacitance/inrush before VBUS reaches 1.4 V (long before the AP33772S can boot or start USB-PD). Works with a minimal PD 3.0 decoy board because the decoy has negligible input capacitance, but **cannot be fixed in ESP32 firmware**.

## Quick Reference for Future Debugging

- **`OPMODE (0x03)`:** Bit 0 = `LGCYMOD` (Legacy 5 V), Bit 1 = `PDMOD` (USB-PD active), Bit 6 = `DR`, Bit 7 = `CCFLIP`.
- **`STATUS (0x01)`:** Bit 0 = `STARTED`, Bit 1 = `READY`, Bit 2 = `NEWPDO`, Bits 3–6 = `UVP / OVP / OCP / OTP`.
- **`PD_MSGRLT (0x33)`:** Bits `[2:0]` = last PD request result (`0 = BUSY/NONE`, `1 = SUCCESS`, `2 = INVALID`, `3 = FAILED/REJECTED`).
- **`PDCONFIG (0x05)`:** Default `0x03` (Bit 0 = `EPR_MODE_EN`, Bit 1 = `PPS_AVS_EN`).
- **`STAT` LED states (AP33772S):** 4 s breathing = normal (`VOUT` ON); solid ON = `VSELMIN` mismatch (`VOUT` OFF); 0.6 s flicker = fault (`UVP/OVP/OCP/OTP`).
