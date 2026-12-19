# ESP32 transmit-power control over ESP-NOW

Can two radios maintain a target received signal level while the path changes? An ESP32-S3 adjusted its transmit-power limit using measurements returned by an ESP32. In the reference-step trials, PID reduced mean absolute error by **67.11%** versus fixed power. PI produced the lowest step error. PID produced the lowest error in a separate obstruction series.

![Physical test bench with the laptop and both ESP32 boards](fig/bench/setup.jpg)

**Experimental bench.** The laptop recorded telemetry and sent settings over USB. The S3 executed the control law locally and continued operating with the serial port closed. The second board returned a radio measurement for every accepted probe.

[Hardware](#1-hardware-and-telemetry) · [Rate tests](#2-selecting-the-update-rate) · [Controller](#3-from-rssi-to-a-power-command) · [Trials](#4-reference-tracking) · [Spanish report](docs/report.pdf)

## 1. Hardware and telemetry

| ESP32-S3 transmitter and controller | ESP32 receiver |
|:---:|:---:|
| ![Breadboard-mounted S3 with external antenna cable](fig/bench/transmitter.jpg) | ![Powered ESP32 with USB connection](fig/bench/receiver.jpg) |
| Native USB for commands and telemetry. External 2.4 GHz antenna. Onboard RGB LED on GPIO48. | USB power. The receiver measures incoming signal strength and sends a reply over the radio. |

These are photographs of the prototype. The two diagrams below were extracted from the report's TikZ figures on page 8. They explain the signal paths. The experiment used physical radios throughout the reported trials. No simulated traces are used as experimental evidence.

![Conceptual architecture showing USB supervision, LED and two wireless paths](fig/bench/architecture.png)

**Data path.** The [receiver firmware](firmware/rx/rx.ino) reads the RSSI from the received frame metadata. Measuring the echo at the S3 would characterize the reverse path. The receiver used an 11 dBm nominal return limit with 10.5 dBm read back through its API.

1. The [S3 firmware](firmware/tx/tx.ino) transmits a packed 13-byte message on channel 6. Three 32-bit fields carry a fixed marker, a session ID and a sequence number. A signed byte starts at zero.
2. The receiver checks sender, size and marker, inserts the forward RSSI and echoes the packet. The S3 matches the session and sequence against its recent transmission records. Both timestamps for round-trip time (RTT) come from the S3 clock.
3. The [local server](etapa3/servidor.py) owns the serial connection and forwards telemetry to the [browser client](etapa3/app.js) over WebSocket. The browser can compare saved runs without processing the radio feedback itself.

## 2. Selecting the update rate

The frequencies below are **probe rates**. The RF channel stayed fixed. The first three runs used 11 dBm for 32 seconds each. A longer test checked continuity at the selected rate.

| Run | Scheduled | Sent | Valid echoes | Echoes/s | Median RTT | 95th percentile RTT |
|---|---:|---:|---:|---:|---:|---:|
| [10 Hz](datos/f10.csv) | 320 | 320 | 320 | 10.00 | 5.406 ms | 11.74 ms |
| [20 Hz](datos/f20.csv) | 640 | 640 | 640 | 20.00 | 6.789 ms | 18.70 ms |
| [50 Hz](datos/f50.csv) | 1,600 | 1,595 | 1,591 | 49.72 | 5.358 ms | 11.14 ms |
| [20 Hz, 120 s](datos/estable.csv) | 2,400 | 2,394 | 2,390 | 19.92 | 5.556 ms | 20.01 ms |

**Why 20 Hz?** At 50 Hz, five slots were skipped because the transmitter was busy and four sent probes lacked a valid echo. These are distinct failure modes. The short 20 Hz trial returned every echo, although the maximum RTT reached 64.40 ms, longer than one 50 ms cycle. The 120-second run missed six slots locally and four replies after transmission. The longest interval between echoes was 144.19 ms, with an interval standard deviation of 8.31 ms. The longer run supports the chosen rate but provides no guarantee of uninterrupted reception.

### Measuring the available control range

![Five power settings and corresponding RSSI samples with segment medians](fig/barrido.png)

**Open-loop characterization.** Each 12-second segment ran at 20 Hz. The shaded first second of each segment was excluded from the median. The graph joins the records without the intervening pauses.

| TX limit (dBm) | 5 | 11 | 15 | 11 | 5 |
|---|---:|---:|---:|---:|---:|
| Median RSSI (dBm) | −53 | −50 | −48 | −51 | −56.5 |
| Standard deviation (dB) | 1.40 | 1.72 | 1.01 | 1.07 | 1.36 |

At the same 5 dBm command the two medians differed by 3.5 dB. A fixed conversion from requested power to RSSI would miss that variation. The attainable reference range must be checked again when the setup moves.

## 3. From RSSI to a power command

![Conceptual negative-feedback loop with actuator quantization and channel disturbances](fig/bench/feedback.png)

**Digital implementation.** The S3 schedules probes every 50 ms. For each fresh measurement it uses the actual elapsed time Δt. The filtered value follows y ← y + (1 − exp(−Δt/0.26)) × (RSSI − y). The error is reference minus filtered RSSI. A positive error means the signal is too weak.

| Stage | Implementation and reason |
|---|---|
| Proportional | Kp = 0.58 acts on the current error. |
| Integral | Ki = 1.2 accumulates error only while active and Δt < 0.2 s. The contribution is bounded to [−6, +4] dB. Integration stops when the error would drive an already saturated command farther outward. |
| Derivative | Kd = 0.035 acts on the negative slope of filtered RSSI. The derivative filter uses Δt / (0.18 + Δt). A reference step alone cannot create a derivative spike. |
| Actuator | The command starts from 11 dBm plus enabled terms. A ±0.63 dB threshold prevents small reversals. Each update changes the limit by at most 1 dB within 5–15 dBm. |
| Recovery | Automatic updates require a new sample no older than 160 ms. At 500 ms without a valid update the lost-link state overrides the normal indicator. A gap over 0.5 s resets filter history. |
| Mode changes | On a transfer into PI or PID the integral is initialized from the previous command minus the bias, proportional and derivative terms, subject to its bounds. |

The green indicator requires one second within ±1 dB. After entry, an absolute error above 1.2 dB clears the stable state. A green LED therefore conveys a time-qualified decision. The instantaneous error and actuator limit remain visible on the dashboard.

## 4. Reference tracking

![Live dashboard showing the reference, filtered RSSI and commanded power](fig/dashboard.png)

**Supervision.** The upper trace compares the reference with filtered RSSI. The lower trace shows the commanded limit. The dashboard screenshot illustrates the interface. The numerical comparison below comes from the four linked CSV files.

![PID reference changes at 7, 14 and 21 seconds and corresponding power commands](fig/escalon_PID.png)

The sequence was −44 → −42 → −46 → −44 dBm, with changes seven seconds apart. Metrics use valid samples from the start marker. A successful transition required one continuous second within ±1 dB with no gap above 160 ms. Entry time is measured to the beginning of that interval and averaged over successful transitions only.

| Mode | Valid samples | MAE (dB) | RMSE (dB) | In band | Entries | Mean entry time |
|---|---:|---:|---:|---:|---:|---:|
| [Fixed, 11 dBm](datos/escalon_Manual.csv) | 546 | 2.40 | 2.88 | 27.84% | 1/3 | 0.00 s |
| [P](datos/escalon_P.csv) | 517 | 1.12 | 1.44 | 55.13% | 2/3 | 0.45 s |
| [PI](datos/escalon_PI.csv) | 560 | 0.44 | 0.68 | 89.64% | 3/3 | 0.35 s |
| [PID](datos/escalon_PID.csv) | 560 | 0.79 | 0.99 | 68.39% | 3/3 | 2.82 s |

The only successful manual transition was already in band. The 0.00 s value must be read with its 1/3 success count. PID reduced MAE from 2.39798 to 0.78869 dB. PI reached all three targets faster on average. Derivative action can respond to measurement noise, but the sequential trials also experienced different channel conditions. The data cannot isolate the effect of the derivative term.

## 5. Obstruction and recovery

### Photographed demonstration at −45 dBm

![Physical obstacle placed between the two boards](fig/bench/obstacle.jpg)

**Physical intervention.** The photograph shows the object between the devices. The dashboard frames below come from the recorded demonstration. Camera and screen capture were paired by condition without exact synchronization.

| Attenuation at 02:15 | Removal at 02:28 |
|:---:|:---:|
| ![Signal falls below target and power begins rising](fig/bench/attenuation.png) | ![Signal exceeds target after removal and power falls](fig/bench/removal.png) |
| −47.9 dBm measured, +2.9 dB error, 9 dBm command. | −43.3 dBm measured, −1.7 dB error, 7 dBm command. |

At 02:21 the panel showed −45.0 dBm with a 12 dBm limit while the obstruction remained. The report table lists −45.0 dBm and 6 dBm for recovery at approximately 02:42. The [embedded frame](fig/bench/recovery.png) shows −45.4 dBm and 7 dBm. A separate check of the original video at 162 seconds showed −44.9 dBm and 6 dBm. All three observations lie within the ±1 dB band. The exact sample used for the table could not be confirmed. These video times identify observed states. They cannot establish the precise settling time.

### Independent book test at −44 dBm

![Separate PID record with operator markers for inserting and removing a book](fig/fisico_PID.png)

In the [PID log](datos/fisico_PID.csv), operator confirmations at 12.55 and 22.65 s mark insertion and removal. Motion could precede the button press. The obstruction was applied manually, so the attenuation was not identical across trials.

| Mode | MAE (dB) | RMSE (dB) | Within ±1 dB | At power limit |
|---|---:|---:|---:|---:|
| [Fixed](datos/fisico_Manual.csv) | 7.40 | 9.92 | 9.4% | 0.0% |
| [P](datos/fisico_P.csv) | 3.33 | 3.56 | 4.6% | 0.5% |
| [PI](datos/fisico_PI.csv) | 1.58 | 2.10 | 45.8% | 41.8% |
| PID | 1.21 | 2.09 | 66.4% | 16.6% |

PID spent less time at a power limit than PI in this series. Once the transmitter reaches a limit, further correction in that direction requires a change in the radio path or reference. The anti-windup logic limits accumulated error but cannot create additional transmit power.

### Fixed target in a different setup

Endpoint medians of −39 and −23 dBm motivated a midpoint of −31 dBm. The [58.65-second run](datos/final.csv) yielded 1,163 valid samples at 19.83 Hz, 0.45 dB MAE, 0.72 dB RMSE and 92.86% within band. Its fixed reference and changed geometry exclude it from the step ranking. The controlled variable is receiver-reported RSSI. The TX setting is a radio power limit, without an independent radiated-power measurement.

## Reproduce the analysis

Run from the repository root with Python 3. The analysis reads the [CSV records](datos), prints metrics and regenerates four PDF plots in [fig](fig). No boards are required for this step.

```sh
python -m pip install matplotlib
python graficas.py
```

## Run the hardware

1. Use Arduino-ESP32 3.3.10. In each [sketch directory](firmware), copy local.h.example to local.h. Define RX_MAC and TX_MAC as six comma-separated hexadecimal bytes for the receiver and transmitter station addresses respectively. Keep these files private.
2. Upload [rx.ino](firmware/rx/rx.ino) to the NodeMCU-32S and [tx.ino](firmware/tx/tx.ino) to the ESP32-S3. The project used 16 MB flash, OPI PSRAM and USB CDC on boot for the S3. Connect its antenna before powering up.
3. Power both boards and close the serial monitor. Install the dashboard dependencies and set PID_PORT to the S3 serial port. The PowerShell example uses COM9. The environment variable replaces the original device-specific USB lookup.

```powershell
python -m pip install pyserial==3.5 aiohttp
$env:PID_PORT = "COM9"
python etapa3/servidor.py --abrir
```

4. Open the dashboard at `http://127.0.0.1:8765`. Check the median RSSI at 5 and 15 dBm in manual mode. Choose a reachable reference between those medians before comparing controllers. The dashboard stores new sessions locally.

The [Spanish report](docs/report.pdf) includes diagrams, photographs, test protocols and source listings with hardware addresses removed.

## Academic context

Control Adaptativo Moderno (E) · Eighth semester, Telecommunications Engineering · Universidad Nacional de San Agustín de Arequipa, Peru · 2026-B

**Project authors, in the original report order**

Adco Aquino Alberth Fabrizio · Bellido Moron Octavio Vidalio · Quispe Manuel Luis Alfredo · Pari Cruz Edwin Brandon
