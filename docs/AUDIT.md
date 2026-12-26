# Drift 1.3 audit guide

The release is one unsigned Windows x64 executable. The source bundle contains the build recipe, icons, silent test programs and documentation. No separate service, installer, updater or external model is required.

## Start with the tray

`drift.c` owns the message loop, playback requests, sign-in preference, one-instance mutex, optional hotkeys and countdown. Launching with no arguments or `--startup` creates an idle tray icon. A second ordinary launch asks the existing process to open its controls. A second startup launch exits quietly. `--quit` requests a clean exit. `--portable` suppresses automatic startup registration for that launch. It still uses the normal settings file and allows explicit startup changes.

`startup.c` uses two values under the current Windows user.

| Location | Value | Purpose |
|---|---|---|
| `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` | `DriftSound` | Quoted executable path followed by `--startup` |
| `HKCU\Software\DriftSound` | `RegisteredCommand` | Last known command, including the local executable path |

The first normal run opts in. Disabling startup removes the Run value and keeps the marker. An absent Run value with an existing marker counts as an opt-out. The registration logic checks ownership before updating a moved executable or changing an entry. Windows startup policy can still override it. The command length limit is 260 characters. A path that exceeds it can still be used with automatic registration disabled.

## Preferences

`settings.c` validates a bounded UTF-8 file under `%LOCALAPPDATA%\DriftSound`. It writes `settings.tmp`, flushes it and replaces `settings.ini` in the same directory. The file has a fixed field order, schema version and a maximum size of 2,048 bytes. Changes coalesce for 400 ms. Quit flushes outstanding changes. A failed read selects temporary defaults for that session. A failed write displays a warning. No settings file is required for playback.

Plaintext fields include mode, ceiling, sleep fade, Ocean movement, seven individual trims, theme, brightness, zoom, descriptions, minimal view, shortcut keys, favorite slot and five optional profiles. Each profile stores both sounds and tones, balance, movement, level, timer, sleep fade and name. Avoid sharing this file or the startup marker with bug reports. Profile names can be personal. Comparison votes, recordings, playback history and the running state are never serialized.

## Audio path

- `mix.h` defines the settings snapshot. Volume and ceiling use half-percentage units. Trim and balance use whole percentage points.
- `player.c` copies a complete snapshot under a short Windows lock, then renders outside the lock. A single worker owns the output. Three 768-frame blocks plus one stop tail use 6 KiB of sample storage. Output is 48 kHz mono signed 16-bit PCM through the default WaveOut mapper. The test renderer also supports 44.1 kHz.
- `sound.h` generates noise and shapes the spectrum. `mixer.h` combines up to two independent streams with complementary weights. Each voice can blend presets during a change. Solo playback retains the SSE2 path. The final digital limiter stays below 22% of full scale. A lower application ceiling also applies to the requested gain.
- The sleep fade uses the absolute deadline and interpolates gain within packets. Control changes do not reset the countdown. Manual Stop signals an event. Up to three packets can already be queued ahead of the 16 ms stop ramp. Device and driver latency add to that delay.
- A stalled return times out after 750 ms. Stop tail drainage has a 100 ms wait limit. The UI waits for an asynchronous completion message before allowing a new worker. A driver that fails to release a device after retry leaves its buffer allocated until process exit to avoid reusing driver-owned memory. Quit has a three-second fallback for a blocked worker.

## Controls and privacy

`panel.c` draws the Win32 controls, keyboard focus and hover descriptions. `options.c` handles profile editing, choices and comparisons. Closing the panel releases its fonts and windows. Enabled shortcuts register with `RegisterHotKey` on the tray host. Drift installs no keyboard hooks and does no input polling.

The release has no network, microphone, telemetry, volume-setting, account or recording code. Its audio imports are the six WaveOut operations for opening, preparing, writing, resetting, unpreparing and closing. Windows may load additional system components. The test programs use substituted output functions, isolated keys and temporary folders. The test instance uses a separate class and mutex.

## Verify the build

Run `.\build.cmd test` on Windows with the x64 MSVC tools and Windows SDK installed. The build uses C11, warnings as errors, size optimization, Control Flow Guard, ASLR, DEP and the Windows Universal CRT. The supplied icons are built in. `icons.ps1` is optional. The release has no third-party runtime package.

Compare `Get-FileHash .\build\Drift.exe -Algorithm SHA256` with the value in SHA256SUMS.txt under [release assets](https://github.com/Trauma-Mama/Drift/releases) using the same toolchain. Toolchain changes can affect the result. The checksum identifies file contents and carries no publisher identity. See [QA](QA-REPORT.md) for tests and limits.
