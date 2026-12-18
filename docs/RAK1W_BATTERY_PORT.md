# RAK1W battery-management port

The contribution base is ZephCore `2ae93b2` on upstream `dev`. The reference
implementation is MeshCore `591501c5` on
`trumpetrhapsody/MeshCore:feature/rak1w-low-voltage-recovery`.

| Area | MeshCore reference | ZephCore port |
| --- | --- | --- |
| TX power | 22 dBm normal, 13 dBm cap, immediate low entry and five-minute recovery hold. | Runtime profile. Three 30-second samples confirm transitions during operation, with a conservative startup state. |
| Automatic recovery | RAK1W System ON, two 30-second samples at 3700 mV, then reboot. | Capability-gated System ON, three 60-second samples. The requested 3400 mV cutoff and 100 mV hysteresis yield 3500 mV recovery. |
| Manual power-off | The reference board has separate manual shutdown behavior. | Uses ZephCore's existing manual System OFF path. |
| APC | Earlier plans assumed APC on ZephCore. | ZephCore removed APC in 1.16.6. The adapter accepts configured power, observes board limits and applies the battery ceiling before transmission. |

The RAK3401 1W devicetree maps battery sense to SAADC AIN3 and lists the FEM
enable and WB_IO2/boost rail separately. The recovery backend parks the radio
and releases those rails while the MCU sleeps between measurements. The
startup guard runs before mesh startup, but Zephyr has already initialized
the regulator and radio devices by then. Sleep current, ADC behavior with the
rails off, startup voltage rebound and brownout response still need physical
validation. ZephCore has a watchdog devicetree alias on this board, while its
firmware does not start a hardware watchdog.

## Opt-in RAK1W settings

```text
set tx 22
set tx.derate 3700 150 13
set shutdown.recovery periodic 100
set autoshutdown 3400
get tx.derate
get shutdown.recovery
```

The RAK1W uses an external FEM. The dBm values above are the firmware radio
settings and require field verification of the resulting RF and current behavior.

## Contribution split

- `feature/battery-tx-derating` adds persistent runtime settings, the TX cap
  and status reporting. It targets upstream `dev`.
- `feature/battery-shutdown-recovery` adds opt-in server auto-shutdown,
  System ON recovery and boot protection. It also targets upstream `dev`
  and can be reviewed separately from TX derating.
- `feature/battery-power-management` combines the two changes for integration
  testing. It is a development branch.

The first migration should use physical USB access. Back up the identity,
admin settings, region/radio parameters and current firmware before changing
firmware. Verify manual shutdown, low-voltage entry, recovery with the rails
off, startup below the recovery threshold, and full-power restoration on
hardware before considering a field deployment. Compare several nights of
battery voltage and airtime against the existing MeshCore installation using
the same radio and receive-mode settings.

Voltage averaging, LPCOMP, comparator calibration and multi-stage caps are
deferred. The present change requires no MeshCore application or over-the-air
protocol changes.

## Automated verification

The local Linux run used ZephCore's sanitized host suite, including its
manifest-pinned LittleFS module. The baseline passed 296 tests. The TX
derating branch passed 298, the standalone recovery branch passed 299 and
the combined branch passed 301.

Zephyr SDK 1.0.1 built the RAK3401 1W repeater baseline and both
contribution branches. The combined branch also built the RAK4631
repeater, room server and sensor, and the Wio Tracker L1 companion. All
targets generated UF2 and DFU packages. On the RAK3401 1W, the combined
repeater build used 255,280 bytes of flash and 85,724 bytes of RAM.
The baseline used 252,268 bytes of flash and 85,724 bytes of RAM.

The fork's GitHub Actions dispatch returned HTTP 404. The test suite and
board builds ran in local Docker instead.
