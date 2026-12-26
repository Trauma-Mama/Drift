# Drift 1.3 QA report

**Version 1.3.0 prerelease** · Windows 11 x64 · 26 December 2026

All audio verification used generated sample data or a substituted device. No sound was played through a physical device. Source review, silent automation and a release rebuild cover the scenarios below. Real listening, comfort and Windows hardware integration remain separate checks.

## Results

| Area | Outcome and evidence |
|---|---|
| Compilation | Release and diagnostic builds compiled with MSVC x64, C11 and warnings as errors. The release is 108,544 bytes. |
| Static checks | The final MSVC code analysis and Cppcheck runs reported no findings in the six production C files. Prior warnings about array bounds, formatting, initialization, annotations and clock width were resolved. |
| Memory diagnostics | MSVC AddressSanitizer passed the sound, mix, simulated device, settings, startup and UI suites. The Debug UI suite also ran with runtime checks. GCC independently passed the mixer tests. |
| Classic compatibility | The 1.2 and 1.3 Classic renderers matched byte for byte on 41,227,200 samples across 63,000 blocks at 44.1 and 48 kHz. Both size and speed optimization comparisons passed. This applies to unchanged solo inputs. |
| Audio properties | Seven sounds passed level, peak, ramp, roughness, spectral and cutoff checks. White, pink and fan characteristics and all four Ocean motion depths were exercised. Filter response was within 0.1 dB of the expected half-power point at the tested cutoffs. |
| Mixer | 52,920 cases passed, including reversed and identical pairs, three tones per layer, five balances, six levels, two modes and two sample rates. The tests also checked solo endpoints, correlated input, half steps, selected ramp durations, interrupted fades, phase continuity, mute and trims. Matrix peak was 18.317% of full scale. |
| Accelerated rendering | 4,147,200,000 samples at 48 kHz, equivalent to 24 hours. Repeated runs produced checksum `9389e3de` and maximum magnitude 6,426 / 32,768, below the 22% limit. |
| Playback endurance | Eight hours on a virtual clock using the production worker, mixer and queue. All 1,800,000 blocks returned in order. The 480 active samples of private commit, resident memory and handle count were stable. The final stop tail was silent. |
| Playback lifecycle | 10,000 complete simulated starts and stops, 100 immediate cancellations, simultaneous control changes and queue pressure passed. The tests injected open, prepare, write, reset, unprepare, close, stalled callback and delayed driver failures. |
| Timer and volume | All 15 timer and fade combinations passed controller checks. Two endpoint fade durations, 10 seconds and 15 minutes, passed per-sample device checks, including quiet levels, timer cancellation, late publication and stop. Mute reached generated digital silence within 40 ms. Output buffering is additional. |
| Controls | 1,000 panel open/close cycles and 100,000 seeded control operations passed, including 10,000 profile loads. Checked profile save, rename, replacement, favorite, preview cancellation, a complete comparison, mute, countdown preservation, keyboard, tray gestures, simulated shortcut conflicts and suspend. |
| Appearance | Exercised three themes, four zoom levels and five DPI settings from 96 to 192 DPI in hidden controls. Checked high-contrast color selection, tooltip behavior and Stop positioning. Offscreen images were visually inspected. |
| Accessibility | Windows Active Accessibility reported button and slider roles and names for six representative controls, including the current volume and tone. This check found and corrected missing slider names. A preliminary UI Automation inspection of hidden controls returned generic pane roles. Full screen-reader behavior remains unverified. |
| Preferences | UTF-8 names, invalid values, oversized and partial data, failed replacement, read locks, interrupted saves, slot privacy and 10,000 generated inputs passed. 9,884 mutated inputs were rejected to defaults. |
| Startup and instances | Temporary registry keys covered registration, opt-out, manual removal, re-enabling, moved paths, quoting and conflicting entries. A separate silent process verified duplicate ordinary launch, duplicate startup and quit. Simulated Explorer recreation recovered the tray icon. |
| Privacy and packaging | Source and import inspection found no network, microphone or system volume changes. No WinMM imports in any of the six silent suites. Release headers showed x64, ASLR, high-entropy addresses, DEP and Control Flow Guard. The package excludes local profiles, registry data, diagnostic binaries and personal paths. |

## Findings and corrections

- Distinct command IDs prevent preview clicks from selecting profile slots. The test now traverses every comparison step and all five slots.
- The sleep envelope is applied within audio blocks. Using half-percent volume steps for the fade could have silenced a low starting level several minutes early.
- Profile names are validated before saving. A bad settings read keeps the original file intact. An incomplete or invalid save cannot replace the last valid file.
- An early stress assertion measured a three-handle increase immediately after asynchronous completion. Two handles dropped after thread teardown and pending work settled. The test now compares idle states with the same two-handle allowance. In the repeated release run, process handles went from 182 to 183, with 27 GDI and 19 USER objects at every 100-cycle checkpoint. The AddressSanitizer run went from 189 to 190 after settling. The one additional handle was stable through the final checkpoints. No continuing increase was observed.
- Steady mixes and ordinary fades met the CPU target. The extreme interruption workload exceeded it. See [benchmark details](BENCHMARKS.md).

## Reproduce the silent checks

Run these commands from the extracted source in PowerShell. Run the process test by itself after any other UI test exits. Its external accessibility check uses the Windows Accessibility assembly.

```powershell
.\build.cmd test
.\build\ui_test.exe --stress
.\instance_test.ps1
.\build\device_test.exe --endurance
.\build\mix_test.exe --long
.\build\ui_test.exe --timing
.\compare\compare-runtime.cmd "..\v1.2\Drift-source" . /O1
.\compare\compare-runtime.cmd "..\v1.2\Drift-source" . /O2
```

The two comparison commands require an extracted 1.2 tree. The separate `.\build\ui_test.exe --soak` option uses eight hours of wall time. The endurance result above used accelerated time. The 48-second timing run used real time. See [test output](test-results.txt) for the recorded runs.

## Outstanding manual checks

1. With permission for physical playback, check the real default device, speaker and headphone loudness, sound changes, sleep fades, Stop latency, unplugging and recovery. An audio driver can add latency or redirect an output. The numerical limits cannot establish listening comfort.
2. In a disposable Windows account, test sign-in, full Explorer restart, actual system suspend/resume, shortcut conflicts in other applications, a moved executable and removal. The automated suite used isolated keys and simulated lifecycle messages.
3. Check pointer interaction and screen-reader speech with visible windows, physical monitors of different DPI, Windows high contrast and a small screen. No desktop layout or accessibility preference was changed.
4. Application Verifier was unavailable without elevated permissions and per-image operating system changes. No elevation was requested. No real sign-in, live hardware listening, or eight-hour wall-clock run is counted as passed.
