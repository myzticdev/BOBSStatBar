# BOBSStatBar 0.1.0

Native C++/Qt plugin for OBS Studio 32.2.2, Windows x64.

Adds four live stats in a single horizontal group immediately to the left of the stock OBS status controls:
- Disk: available free space on the configured recording volume.
- Render: average frame rendering time (ms).
- Render Lag: missed / total frames (percentage).
- Encode Lag: skipped / total frames (percentage).

All original OBS controls are left in place (streaming and recording timers, CPU, FPS, network connection, dropped frames, bitrate, etc.). The plugin locates the existing expanding message area and appends its own single-row widget within it. If the named area is unavailable, it inserts a widget ahead of the existing status widget without replacing it. At very narrow window widths the extra minimum width may require enlarging OBS; no new row is added. Text inherits the theme except optional warning colors.

Settings and Reset Counters are in the Tools menu. The four indicators refresh once a second, can be disabled individually and settings persist in the plugin's own config directory. The counters use the same underlying libobs frame counters and percentage formulas as OBS Stats; they reset at plugin initialization, on counter rollback and on the plugin's reset action. A reset performed in OBS's native Stats panel does not reset this plugin (native baselines are private), so the values can diverge after an independent reset. Inactive custom FFmpeg output-to-URL has no recording disk; the disk indicator shows unavailable rather than guessing. This version displays GB/TB using binary units, like OBS.

## Windows build
The source can be built locally or using the repository’s GitHub Actions workflow. Windows in-app testing is pending.

Install Git, CMake 3.30.5 or newer, Visual Studio 2022 or its Build Tools with Desktop development with C++ and Windows SDK 10.0.22621. Open PowerShell in the extracted directory:
```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Build-Windows.ps1
```
The script downloads the official OBS plugin template (pinned commit), OBS 32.2.2 source and official dependency packages with the versions/checksums from that OBS release. It builds with MSVC and packages only the new DLL and installation instructions. First build may take several minutes and significant disk space.

The resulting package should be in `dist/BOBSStatBar-Windows-x64.zip`. Follow INSTALL.txt. Do not install the source ZIP as though it were a DLL.

## GitHub Actions (alternative: no compiler needed on your PC)
Open this repository’s Actions tab and select **Build Windows OBS 32.2.2 plugin**. The workflow runs on pushes to main; you can also use **Run workflow**. Download the artifact and extract the inner ZIP; follow INSTALL.txt. No account secrets are required.

## Testing
The platform-independent tests in tests/metrics_test.cpp verify counter baselines, resets, percentages and warning thresholds. Run them using any C++17 compiler, e.g.:
```sh
g++ -std=c++17 -Wall -Wextra -Werror tests/metrics_test.cpp -o metrics-test
./metrics-test
```

Windows smoke test (pending):
1. Open OBS 32.2.2 with the plugin installed and verify the four stats are in one row.
2. Start recording and streaming separately and confirm original timers, network status, bitrate, CPU and FPS remain.
3. Compare plugin counts to the native Stats window after resetting both nearly simultaneously.
4. Change the recording folder to a different drive and check disk capacity updates.
5. Confirm Tools settings persist after restart, and that warning colors are legible on the selected theme.
6. Quit OBS, uninstall just the new DLL, and check OBS starts normally.

## References
- OBS Studio source (32.2.2): https://github.com/obsproject/obs-studio/tree/32.2.2
- OBS plugin template: https://github.com/obsproject/obs-plugintemplate/tree/3e7d7ac3b5342cd7d9b88890b9c70b472d1520fc
- OBS Frontend API: https://docs.obsproject.com/reference-frontend-api
- Qt Widgets: https://doc.qt.io/qt-6/qstatusbar.html

Source licensed GPL-2.0-or-later to remain compatible with OBS Studio.
