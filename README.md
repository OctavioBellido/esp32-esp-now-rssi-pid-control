# ESP32 transmit-power control over ESP-NOW

The experiment tested whether feedback could keep received signal strength near a target as the reference or radio path changed. An ESP32-S3 adjusts transmit power using RSSI measurements returned by a second ESP32. The controller runs on the S3. A local Python dashboard displays telemetry and changes parameters over USB.

![Dashboard showing reference tracking and transmit power](fig/dashboard.png)

## Feedback loop

The S3 sends a probe on channel 6. The receiver returns the forward-link RSSI in an ESP-NOW echo. The S3 filters the measurement, computes the tracking error and updates transmit power. The experiment compared fixed power, P, PI and PID using reference steps and a separate physical obstruction test.

![Reference steps, filtered RSSI and power command](fig/escalon_PID.png)

## Experimental results

Mean absolute error (MAE) uses valid samples from the start marker. The acceptance band is ±1 dB around the reference.

| Mode | Step MAE (dB) | Steps within band | Obstruction MAE (dB) |
|---|---:|---:|---:|
| Fixed power | 2.40 | 27.84% | 7.40 |
| P | 1.12 | 55.13% | 3.33 |
| PI | 0.44 | 89.64% | 1.58 |
| PID | 0.79 | 68.39% | 1.21 |

PID reduced step MAE by **67.11%** relative to fixed power. PI tracked the steps most closely. PID had the lowest MAE in the [obstruction trial](fig/fisico_PID.png). The runs contain different numbers of valid samples.

A [separate run](datos/final.csv) at −31 dBm yielded 1,163 valid measurements, 0.45 dB MAE, 0.72 dB RMSE and 92.86% within band. This run used a different setup and a fixed target.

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
