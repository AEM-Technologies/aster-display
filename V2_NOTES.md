# Aster Display v2 investigation

The project targets the AOC AG276QZD2, EDID identifier `AOCA610`. The local G-Menu installation was examined through the Electron renderer bundle, .NET metadata, the local service, its diagnostics, and observed calls to WinUSB. The monitor was then probed independently on DisplayPort with a GeForce RTX 4070 Laptop GPU. Aster issues its own requests through Windows and the installed NVIDIA driver.

## Display

| Control | What G-Menu does | Preview support |
| --- | --- | --- |
| Monitor volume and mute | DDC/CI `0x62` and `0x8D` | Read and write. This firmware reports a volume of zero while muted. Aster saves the previous volume per monitor and writes it back if the unmute command leaves mute active. |
| Input selection | DDC/CI `0x60`. The attached display advertises DP1, DP2, HDMI1 and HDMI2. | Read and explicit confirmation before switching. The current DP1 input was verified. Cross-input switching still needs a second signal connected to this monitor. |
| Color gamut | Extended DDC/CI `E2 A0 20`. The monitor and G-Menu agree on `00` for panel native, `02` for sRGB and `04` for DCI-P3. | Read, write and confirm in SDR. The blue light filter requires panel-native gamut. |
| Refresh rate counter and crosshair | Extended DDC/CI `F8 E1 5B` and `F8 E1 5A`. The counter displays the monitor's vertical frequency in a selected corner. | Settings read back on the monitor. Overlay visibility with NVIDIA still needs a visual check. The AOC manual lists AMD for the counter. |
| USB charging | Extended DDC/CI `F8 E1 56`. | On/off setting read back from the monitor. Charging current was outside the test. |
| Resolution and orientation | Windows display modes and rotation. | Shortcut to Windows Display settings. |
| Image ratio, DCR, sync message | The ratio control was disabled in G-Menu at 2560 × 1440 on this setup. G-Menu reported DCR unsupported. Sync message is a G-Menu notification preference. | Deferred. |

## Rear lighting

G-Menu distinguishes the monitor's internal Light FX presets from a USB lighting device. The panel with the color picker and pulsation slider uses USB. The panel with the intensity, effect and pattern selectors uses the monitor. The local G-Menu service also made WinUSB calls to release USB lighting control before sending a monitor Light FX command. The USB interface identifies as `05F6:AC37` on this unit.

Aster uses the monitor's extended DDC/CI controls. Intensity, effect and pattern are `F8 E1 60`, `61` and `62`. On the tested configuration, the monitor accepted effect and pattern changes with the lighting enabled. With the fixed effect and the custom pattern, `F8 E1 66`–`68` accepted RGB channel changes from 0 to 100. The monitor returned values for `63`–`65` but rejected changes in that configuration. The USB workflow, including free-running random color, pulsation speed and lighting synchronization, still needs its own readback and restoration tests.

## OLED Care

G-Menu's logs show it querying the monitor's own pixel orbiting, screen saver, auto warning, logo protection, boundary dimmer, taskbar dimmer and thermal protection settings. OLED Care work was limited to inspecting G-Menu and its logs. The settings and maintenance actions are deferred.

The [AOC OLED Care guide](https://www.aoc.com/api/asset/pi53539?ext=pdf&name=AGONBYAOC_OLED+CARE+GUIDE_2026) describes fewer levels for several controls than G-Menu lists on this setup. A later pass needs to verify the accepted values, effective behavior, and firmware differences separately. The [AG276QZD2 manual](https://www.aoc.com/api/asset/pi34001?ext=pdf&name=AG276QZD2_English) describes the panel settings and identifies the frequency counter as an OSD function.

## Extended DDC/CI transport

The Windows DXVA2 monitor API accepts one-byte VCP selectors. The AG276QZD2's extended commands use three-byte selectors. Aster resolves the same active Windows display through NVAPI and validates the returned feature identifier, length and checksum before using any extended readback. Test coverage is currently NVIDIA with DisplayPort. Other GPU drivers can still use the Windows DDC/CI controls when the monitor answers those reads. [Microsoft monitor API](https://learn.microsoft.com/en-us/windows/win32/monitor/using-the-low-level-monitor-configuration-functions) · [NVIDIA I²C API](https://docs.nvidia.com/nvapi/group__i2capi.html)
