# Drift

A small, offline sound player for **Windows 11 x64**. Blend soft rain with brown noise, settle on a steady fan, or find a sound you like by comparing two at a time.

**[Download for Windows](https://github.com/Trauma-Mama/Drift/releases)** · [User guide](docs/GUIDE.md) · [How Drift evolved](docs/EVOLUTION.md) · [Test results](docs/QA-REPORT.md)

![Drift in Sensitive Mode, stopped at 2% with brown noise selected](docs/images/controls.png)

## First listen

1. Download **Drift.exe** from the release assets and keep it in a folder you intend to use. The executable is unsigned and needs no installer.
2. Open Drift and click the waveform near the Windows clock. **Drift always starts silent.** The first normal launch also enables startup at sign-in. To try it without registering for startup, run `.\Drift.exe --portable` from PowerShell.
3. Choose a sound and press **Start sound**. Sensitive Mode starts at 2% and fades in over eight seconds. The adjustable ceiling starts at 20%.

Press **Esc** while the controls have focus or middle-click the tray icon to stop. Closing the main panel keeps the sound playing. Right-click the icon to change volume, turn off **Start with Windows** or quit.

## Find a sound that fits

Drift generates seven sounds locally as you listen. Choose brown, white or pink noise, soft rain, ocean, a steady fan or filtered broadband noise. Hover over a sound to read its description without playing it.

- **Mix two sounds.** Try 70% brown noise with 30% rain. Adjust the balance and tone, then save the mix in one of five profiles.
- **Compare by ear.** Find My Sound gives you pairs to try at your own pace. You start each preview. Your answers disappear when you leave.
- **Set a sleep timer.** Choose 15, 30 or 60 minutes and a fade from 10 seconds to 15 minutes.
- **Keep it simple.** Switch to the minimal player, enlarge the text or turn off hover descriptions. Global shortcuts are optional.

![Minimal player with volume controls and one large playback button](docs/images/minimal.png)

[See the mixer](docs/images/mixer.png) · [Explore Settings](docs/images/settings.png) · [Preview the sage theme](docs/images/sage.png)

## Privacy and volume

No account, network connection, microphone or telemetry. Preferences and profiles stay on your computer. The [audit guide](docs/AUDIT.md) lists the files, registry entries and permissions. Drift leaves Windows volume alone. Its percentages control the generated signal. Actual loudness depends on your equipment and system volume.

## Build and test

The repository contains the C11 source. Install Visual Studio 2022 Build Tools with the x64 C++ tools and a Windows SDK. From the repository root, run the following in PowerShell.

```powershell
.\build.cmd test
```

This builds `build\Drift.exe` and runs six silent test programs. For a build alone, use `.\build.cmd`. Neither command launches the player.

The 106 KiB executable was rebuilt from source and checked against the release hash. The [QA report](docs/QA-REPORT.md) covers the simulated audio runs and remaining physical-device checks. [Benchmarks](docs/BENCHMARKS.md) include memory, CPU and the rapid-switching stress case.

[What changed in 1.3](CHANGELOG.md) · [Raw test output](docs/test-results.txt) · [Raw benchmarks](docs/measurements.txt)
