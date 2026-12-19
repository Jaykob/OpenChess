# SPICE check: column driver and row read path

[`matrix_sim.py`](matrix_sim.py) simulates the sensor matrix with ngspice. It uses the ngspice library that ships with
KiCad, so nothing else needs to be installed:

```sh
python3 hardware/sim/matrix_sim.py      # optional argument: path to libngspice
```

## Circuit

- 74HC595 output → 1 kΩ → 2N3906 base. Emitter on +5 V, collector feeds the 8 A3144 sensors of one column.
  The column is **on when the 595 output is low** (`SR_INVERT_OUTPUTS = 1`).
- A3144 output (open collector) → row line with 10 kΩ pull-up to 3.3 V → ESP32 input.
- The scan step the firmware performs: the RCLK latch switches column *k* off and column *k+1* on at the same
  instant, then the firmware waits 100 µs and reads the 8 rows.

## Results (2N3906 standard model)

**DC: active column.** The worst case combines 4.75 V rail, 9 mA per sensor (A3144 datasheet maximum, 8 sensors = 72 mA),
and a weak 595 output (110 Ω).

| Rail | Sensors | Column voltage | V<sub>CE</sub> | I<sub>C</sub> | I<sub>B</sub> |
|---|---|---|---|---|---|
| 5.00 V | 4.4 mA typ | 4.87 V | 126 mV | 34 mA | 3.9 mA |
| 5.00 V | 9 mA max | 4.77 V | 235 mV | 69 mA | 3.7 mA |
| 4.75 V | 9 mA max | **4.52 V** | 226 mV | 65 mA | 3.5 mA |

- The transistor is fully saturated in every case: forced β ≤ 19, while the 2N3906 offers 30 or more at 50–100 mA.
- What remains is mostly the transistor's internal collector resistance. A smaller base resistor would gain only about 15 mV, so 1 kΩ stays.
- The A3144 needs at least 4.5 V. Even the doubly pessimistic case meets that. The IP5306 module normally delivers 5.0–5.1 V.
- The 595 sinks only 3.5–4 mA per active column, well inside its ±6 mA rating.
- An inactive column sits at 0 V (595 output high = emitter voltage, so the transistor is fully off).

**Transient: scan step**, worst case (4.75 V, 9 mA per sensor, 110 Ω, 10 µA leakage per sensor on the row):

| | Time after the latch |
|---|---|
| New column above 4.5 V | 0.1 µs |
| Old column below 1 V | 0.23 µs |
| Row high → low (magnet on the new column) | 0.04 µs |
| Row low → high (magnet only on the old column) | 2.3 µs without leakage, 7.1 µs with worst-case leakage |
| Row voltage at the read (100 µs), no magnet | 3.30 V, or 2.50 V with worst-case leakage (ESP32 V<sub>IH</sub> = 2.475 V) |
| Row voltage at the read, magnet | 0.02 V (V<sub>IL</sub> = 0.825 V) |

![Scan step](matrix_scan_step.svg)

**Conclusion:**
- The electrical part settles in well under 10 µs, so the firmware's 100 µs wait has more than a factor of 10 in reserve.
- The rest of the wait covers the Hall sensor's own power-on time after its supply comes up. That time is not in the SPICE model. Comparable Hall switches specify a few tens of µs.
- The only tight value is the row high level in the theoretical worst case: all 8 sensors leaking their datasheet maximum, which is specified at 24 V.
  - At 3.3 V the real leakage is far lower.
  - If rows ever read falsely "occupied", use 4.7 kΩ pull-ups instead of 10 kΩ.

## Model assumptions

- A3144 supply modelled as a resistor (4.4 mA typ / 9 mA max at 5 V).
- A3144 output modelled as a switch that conducts when its supply is above 3.6 V and a magnet is present.
- 150 pF on each column line and each row line (wire plus 8 sensor pins).
- 74HC595 output resistance: 50 Ω typical, 110 Ω worst case.
- ESP32 thresholds: V<sub>IH</sub> = 0.75 × 3.3 V, V<sub>IL</sub> = 0.25 × 3.3 V.
