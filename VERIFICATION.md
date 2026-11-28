# Hardware verification

The tests used an AOC AG276QZD2 (`AOCA610`) connected via DisplayPort to Windows 11 Pro x64, build 26300.

## DDC/CI and responsiveness

| Operation | Result | Time |
| --- | --- | ---: |
| Windows display detection and DXVA2 open | One active AG276QZD2 and one physical monitor | 0.25 ms and 0.60 ms |
| MCCS capability string | MCCS 2.2 with brightness VCP `0x10` and contrast VCP `0x12` | 4.62 s |
| `GetMonitorCapabilities` | Returned `0xC0262587` | 4.65 s |
| High-level and direct VCP reads | Both controls reported the same values and a range of 0–100 | About 62 ms each |
| Direct VCP writes and readback | One-unit change and restoration confirmed for each control | 61–62 ms per write, 62–63 ms per readback |

The application uses direct VCP reads and writes. The slower capability query is available in the companion probe. [Windows display detection](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-querydisplayconfig) · [Windows DDC/CI calls](https://learn.microsoft.com/en-us/windows/win32/monitor/using-the-low-level-monitor-configuration-functions)

| App measurement | Time |
| --- | ---: |
| Entry into `wWinMain` to completion of the first `WM_PAINT`, two v1.0 launches | 84–99 ms |
| Entry into `wWinMain` to completion of the first two hardware reads | 225–242 ms |
| Slider input to updated value labels | 0.9–4.6 ms |
| Win32 text-input round trip during a refresh | 3.5 ms |
| Isolated slider request to confirmed readback, including coalescing | 211–224 ms |
| Two-setting profile request to the second confirmation | 347 ms |

These timing measurements describe application events. Display compositor and panel latency are outside the measurement.

Six successive brightness positions produced one hardware write, at the final position. A profile was saved, recalled after restarting the application, and verified by reading the monitor again.

## Windows HDR and blue light filter

In v1.1, the app switched Windows from SDR to HDR and back. The Windows diagnostic reported `Enabled 1, Mode 2` and then `Enabled 0, Mode 0`. HDR locked the SDR controls. At the first SDR readback the driver briefly rejected DDC/CI reads. A later automatic retry restored the controls about 6.4 seconds after the mode change.

| App measurement | Time |
| --- | ---: |
| First paint in two v1.1 launches | 85–91 ms |
| Enable Windows HDR, including confirmation and first read attempt | 567 ms |
| Switch to SDR, including confirmation and first read attempt | 801 ms |
| Enable and verify the blue light filter | 614 ms |
| Disable the filter and verify restoration | 435 ms |

The filter switched the color preset from `0x05` to User (`0x0B`) and changed the blue gain from 50 to 40. The app detected the filter after a restart and again after returning from HDR. Disabling the filter restored the prior preset and gain. The 20% reduction refers to the monitor gain setting. [AOC monitor manual, Color Setup](https://www.aoc.com/api/asset/pi34001?ext=pdf&name=AG276QZD2_English)

## Simulated scenarios and coverage limits

- A simulated Windows suspend notification interrupted a pending write. A resume notification and fresh read restored the controls.
- Adding 2.2 seconds to the first hardware read still allowed the window to paint in 84 ms. A text-input round trip while the read was blocked took 1.2 ms.
- A simulated write refusal kept the requested value and last confirmed value visible. Simulated disconnection disabled the sliders, and simulated reconnection triggered a fresh read.

Physical disconnection, actual display or PC sleep, hardware write refusals, HDMI, docks, KVMs, and multi-monitor configurations still need hardware testing.

## English release (v1.2.0)

The release build was tested on the same hardware. The English interface displayed and confirmed brightness and contrast, enabled and disabled Windows HDR, and restored the previous color settings after applying the blue light filter. The application also loaded and recalled a profile in the original file format. The standalone probe confirmed the final display state in SDR.

## Language selector (v1.2.1)

The Windows x64 release switched both ways between English and French through the dropdown and retained each selection after restarting. Profile status messages updated in place, and the profile replacement dialog displayed localized buttons. Brightness and contrast remained at their original values during the language tests.

## Version 2 preview

The release build was tested over DisplayPort on the AG276QZD2 with a GeForce RTX 4070 Laptop GPU. It applied and confirmed monitor volume, mute and unmute across an application restart, sRGB and DCI-P3, the refresh rate counter setting, the crosshair setting, USB charging, Light FX intensity, fixed and breathing effects, and all three custom RGB channels. The monitor selected the custom pattern on entry to the fixed effect and restored the rainbow pattern on return to breathing. The independent probe confirmed the original values after the test. The input-change dialog was cancelled before any command was sent from Aster.

Windows HDR was switched on and off. The new controls were read-only in HDR and recovered in SDR. Simulated suspend and resume also disabled and recovered the controls. The new pages switched live between English and French. An existing-format profile was saved, loaded after restart and applied on hardware. Six rapid brightness positions produced one write at the final value.

| Measurement | Observed time |
| --- | ---: |
| First paint, two preview launches | 120–125 ms |
| First opening of the Monitor page | 282 ms |
| Option input to local update | 1.1–4.3 ms |
| Win32 text round trip during option discovery | 0.18 ms |
| Standard DDC/CI read of volume, mute or input | 54–63 ms |
| Extended DDC/CI read, including bus pacing | 123–140 ms |
| Volume change to confirmation, including coalescing | 210–213 ms |
| Extended option change to confirmation, including coalescing | 400–434 ms |

Switching the actual video input, visual confirmation of the overlays, charging current, USB lighting synchronization, and additional GPU and connection configurations need further testing. See [v2 investigation notes](V2_NOTES.md) for OLED Care and RGB coverage.
