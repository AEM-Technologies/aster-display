# Aster Display

Aster Display is a lightweight Windows utility for the AOC AG276QZD2. It controls brightness and contrast over DDC/CI, switches Windows HDR on or off for the monitor, and offers a single blue light filter in SDR. It runs as a standalone x64 executable built with C++20 and Win32.

[Download Aster Display](https://github.com/AEM-Technologies/aster-display/releases/latest)

## Use Aster Display

Use the **Language** selector in the top right to switch between **English** and **Français**. The interface updates immediately and remembers your choice after restarting. English is the default.

1. Run `AsterDisplay.exe` in your local Windows session. If the monitor is detected but readings fail, check that DDC/CI is enabled in the monitor menu.
2. Move the **Brightness** or **Contrast** slider. The `→` marks the requested value while the line below the slider shows the last value confirmed by the monitor. A worker thread handles monitor I/O and coalesces rapid slider changes.
3. Click **Refresh** to read the current settings again.
4. Enter a profile name and click **Save** to keep the available, confirmed brightness and contrast values. Select a profile and click **Apply** to recall it.

### HDR and blue light filter

- **Enable HDR** and **Switch to SDR** change the Windows HDR setting for the AG276QZD2. The display can briefly blank as Windows changes the signal. Brightness and contrast are read-only while HDR is enabled.
- **Enable filter** selects the monitor's User color preset and sets its blue gain to 80% of the original value. **Disable filter** restores the original preset and gain. The filter works in SDR and its restoration data survives an app restart.
- If the monitor's color settings change while the filter is active, use **Restore colors** to return to the saved settings. Monitor modes such as sRGB or DCI-P3 can lock color adjustments. [AOC monitor manual, Color Setup](https://www.aoc.com/api/asset/pi34001?ext=pdf&name=AG276QZD2_English)

Existing profiles from the French releases remain in `%LOCALAPPDATA%\AsterEcran\profils.tsv`. The filter's restoration data remains in `HKCU\Software\AsterEcran`. Windows display and power notifications trigger a refresh after reconnection or resume. Aster identifies the AG276QZD2 by its `AOCA610` device ID and disables controls when the display target is ambiguous.

### Version 2 preview

- **Monitor** adds the monitor's volume, mute, video input, panel-native/sRGB/DCI-P3 gamut, on-screen refresh rate counter, crosshair, and USB charging. The input selector asks for confirmation because the screen may lose the current signal. The Windows display settings shortcut opens the system controls for resolution, refresh rate, and orientation.
- **Rear lighting** adds the monitor's Light FX intensity, effect and color pattern. Turn on the lighting before editing its effect or pattern. Select **Static** and **Custom (monitor)** to edit red, green and blue. The lighting sliders use the monitor's 0–100 channel range.
- The new hardware controls are enabled in SDR after successful reads. Volume, mute and input use Windows DDC/CI. The other preview controls require a compatible NVIDIA driver for the monitor's extended DDC/CI commands. Local profiles save confirmed brightness and contrast values.

See [the v2 investigation notes](V2_NOTES.md) for the distinction between the two Light FX panels in G-Menu and the open OLED Care work.

## Build from source

Install Visual Studio 2022 or 2026 (or the matching Build Tools), the **Desktop development with C++** workload, and Windows SDK **10.0.26100.0**. Use CMake 3.21 or later for VS 2022, or CMake 4.2 or later for VS 2026.

Run from the repository in PowerShell:

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64 "-DCMAKE_SYSTEM_VERSION=10.0.26100.0"
cmake --build build --config Release
cmake --install build --config Release --prefix dist
```

For Visual Studio 2022, use the `"Visual Studio 17 2022"` generator. The build installs `dist\AsterDisplay.exe` with a statically linked C++ runtime.

## Diagnostics

Close Aster Display before using the companion DDC/CI probe. With no options it detects the monitor and reads brightness and contrast. `--capabilities` also prints the capability string. `--test-and-restore` changes brightness and contrast by one unit each in SDR and attempts to restore and confirm the original values. `--options` reads the v2 monitor and lighting controls.

```powershell
.\build\Release\DdcProbe.exe
.\build\Release\DdcProbe.exe --capabilities
.\build\Release\DdcProbe.exe --test-and-restore
.\build\Release\DdcProbe.exe --options
.\dist\AsterDisplay.exe --log aster-display.log
```

See [hardware verification](VERIFICATION.md) for measured timings and scenarios that still need testing.

## License

[MIT](LICENSE)
