# Using Drift 1.3

Drift is a free tinnitus masking app for Windows 11 x64. It generates background sounds on your PC and works offline. You can choose one sound, mix two together or compare them before you decide.

![Drift in Sensitive Mode](images/controls.png)

## Open Drift

Download [Drift.exe](https://github.com/Trauma-Mama/Drift/releases/latest/download/Drift.exe) or build it from source using the steps below. The download is unsigned and needs no installer.

1. If another copy is running, choose **Quit Drift** in its tray menu when you're ready. Otherwise a second launch opens the older copy's controls.
2. Keep `Drift.exe` in a folder you intend to use. **The first normal launch registers Drift to start at sign-in.** A previous startup opt-out carries over. To try it without automatic registration, run `.\Drift.exe --portable` from PowerShell. Both modes use your local preferences.
3. Click the waveform near the clock, or look under the hidden icons arrow. Drift always launches stopped. Pick a sound and press **Start sound** when ready.
4. Use **Stop sound**, press **Esc** with the controls focused, or middle-click the tray icon to stop. Closing or minimizing the main controls keeps playback in the tray. Closing a comparison stops the preview.

Drift uses the Windows default output. It leaves Windows volume alone. Percentages describe Drift's own digital gain. Actual loudness varies by device, system volume and sound. Drift has no microphone, hearing test or loudness calibration.

## Listening

| Control | Sensitive, the default | Classic |
|---|---|---|
| Level on a fresh launch | 2% | 10% |
| Fade in | 8 seconds | 2 seconds |
| Change sound | 3 seconds | 350 milliseconds |
| Volume button or arrow | 0.5 points | 1 point |
| Tray or shortcut adjustment | 1 point | 5 points |

The **volume ceiling** starts at 20% and applies in both modes. The slider spans zero to that ceiling. Click above the current volume for one small increase. Drag the grip to make a larger change. Lowering the ceiling can lower playback. Raising it leaves the current level alone. Stop and unmute limit the next level to the starting level or less.

Hover over a sound or focus it with Tab for a description. Brown noise is a low rumble. Soft rain is a continuous wash. Ocean has slow swells. Steady fan combines airflow and a low whir. White noise is bright and even. Pink noise has more bass. Filtered broadband lets you adjust a cutoff from 300 to 12,000 Hz. White and pink noise have fixed tone.

Choose **Off**, **15**, **30** or **60 minutes** for sleep. Setting a timer during playback starts a new countdown. Closing the panel leaves it running. Sleep fade changes apply to the next countdown. Suspend stops playback.

## Settings

![Drift settings](images/settings.png)

- **Listening** changes the mode, volume ceiling, sleep fade and Ocean movement. Select a primary sound before adjusting its individual level. At 100% it plays at its original level. Reduce it if it stands out. That adjustment follows the sound into mixes.
- **Mixer** offers four starting combinations and any two sounds. Adjust the primary tone on the main panel. Choose the second tone and its share here. Zero plays only the primary. At 100% you hear only the second. Identical sounds collapse to the primary. Use **Solo** to clear the mix.
- **Profiles** holds five named choices. Pick a slot, enter a name and save. Replacing an occupied slot takes a second click. Loading preserves mute, can lower the current volume and keeps an active countdown. A saved level acts as an upper bound. Mark one profile as your favorite for the optional shortcut.
- **Appearance** changes the theme, text brightness, size, description delay and minimal player. At large sizes, scroll or use Tab. Stop stays in view. To return from the minimal player, open **Settings → Appearance** and turn it off.
- **Shortcuts** are off initially. Choose a letter, digit or arrow to pair with Ctrl + Alt. Play favorite only starts when stopped with a favorite selected and a nonzero level. Stop never starts playback. If a key is busy, choose another.
- **Find My Sound** starts with the player stopped. Play A, stop, then play B. Rate B against A. Better keeps B. Same or Worse keeps A. Continue through tone and Ocean movement where applicable. Previews are capped at 2% or your lower current level. Save the result to a profile if you wish. Ratings disappear when you leave.

![Two-sound mixer](images/mixer.png)

View the [minimal player](images/minimal.png), [muted sage theme at 125%](images/sage.png) or a [sound description](images/tooltip.png).

Use **Tab** or **Shift + Tab** to move between controls, **Enter** or **Space** for buttons, and the arrow keys for sliders. Esc stops playback first, then backs out of settings or hides the player. Right-click the tray icon for playback, volume, mute, sound, timer, settings and startup controls.

## Remove or roll back

Clear **Start with Windows** in the tray menu, choose **Quit Drift**, then remove the executable. Running `.\Drift.exe --quit` also closes the current instance. To roll back, start the older executable after quitting. Earlier versions ignore 1.3 preferences.

Preferences and profile names are plain text in `%LOCALAPPDATA%\DriftSound\settings.ini`. To reset them, quit Drift and move that file aside. If the file is unreadable, Drift uses quiet defaults and keeps changes temporary to protect the original. An interrupted save may leave settings.tmp in the same directory. The separate startup marker preserves your opt-out and records the previous executable path. The [audit guide](AUDIT.md) lists both registry values.

## Build and check

Use Visual Studio 2022 Build Tools with the x64 C++ toolchain and a Windows SDK. Run `.\build.cmd test` from this folder. It creates `build\Drift.exe` and runs the silent tests. Running `.\build.cmd` alone skips testing. Neither command launches the release player.

Read the [audit guide](AUDIT.md), [QA results](QA-REPORT.md), [benchmark notes](BENCHMARKS.md) and [changes](../CHANGELOG.md).
