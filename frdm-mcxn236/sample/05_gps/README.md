# GPS Sample — FRDM-MCXN236

This sample reads NMEA data from a GY-NEO6MV2/NEO-6M-compatible GNSS receiver connected to the FRDM-MCXN236 UART.

## What this sample does

- Uses Zephyr's generic NMEA GNSS driver on `flexcomm2_lpuart2` at 9600 baud.
- Logs UTC and India Standard Time (IST, UTC+05:30).
- Reports fix quality, latitude, longitude, altitude, satellites used, and HDOP every five seconds.
- Reports the number of satellites in view and tracked every 15 seconds.
- Uses deferred logging and omits the driver's verbose GNSS dump to keep output concise.

Coordinates are printed in decimal degrees, rounded to six decimal places. UTC date/time is available after the receiver provides a valid GNSS fix.

## Hardware connections

Connect the GNSS module to the UART pins configured by the overlay:

- GNSS TX to the board's UART RX
- GNSS RX to the board's UART TX
- GNSS ground to board ground
- Power the module according to its specifications

For a reliable fix, place the antenna outdoors with a clear view of the sky. A cold start can take several minutes.

## Device tree configuration

The overlay assigns the `gnss` alias and enables the UART-backed generic NMEA receiver:

```dts
/ {
    aliases {
        gnss = &gnss_neo6m;
    };
};

&pinctrl {
    pinmux_flexcomm2_lpuart: pinmux_flexcomm2_lpuart {
        group0 {
            pinmux = <FC2_P2_PIO4_2>, <FC2_P3_PIO4_3>;
            slew-rate = "fast";
            drive-strength = "low";
            input-enable;
        };
    };
};

&flexcomm2 {
    status = "okay";
};

&flexcomm2_lpuart2 {
    pinctrl-0 = <&pinmux_flexcomm2_lpuart>;
    pinctrl-names = "default";
    current-speed = <9600>;
    status = "okay";

    gnss_neo6m: gnss-nmea-generic {
        compatible = "gnss-nmea-generic";
    };
};
```

See [boards/frdm_mcxn236.overlay](./boards/frdm_mcxn236.overlay) for the complete pin configuration.

## Example output

```text
[00:00:01.089,000] <inf> gps_sample: UTC 2026-12-02 14:00:18 | IST 2026-12-02 19:30:18
[00:00:01.089,000] <inf> gps_sample: GNSS fix (SPS): lat=12.847306 lon=77.680431 alt=961.0 m used=5 HDOP=2.46
[00:00:01.361,000] <inf> gps_sample: Satellites: 9 tracked, 12 in view
```

When there is no fix, the sample reports the fix status and quality. The satellite summary is separate: satellites tracked by the receiver are not necessarily all used in the position solution.

## Build and flash

From the Zephyr workspace root:

```bash
west build -p auto -b frdm_mcxn236 platform-zephyr/frdm-mcxn236/sample/05_gps
west flash
```

## Files

- [src/main.c](./src/main.c)
- [boards/frdm_mcxn236.overlay](./boards/frdm_mcxn236.overlay)
- [prj.conf](./prj.conf)
- [CMakeLists.txt](./CMakeLists.txt)
