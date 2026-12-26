# Changes in Drift 1.3

## Listening

- New installations start stopped in Sensitive Mode, at 2% with an eight-second fade and a 20% adjustable ceiling. Classic keeps the original timing and increments.
- Small volume steps and guarded increases make the slider easier to use. Individual sounds can be turned down independently.
- The mixer combines two sounds, with separate tone controls and four suggested blends. Ocean now has four movement settings.
- Five sleep fade lengths range from ten seconds to fifteen minutes. The fade follows the countdown smoothly even at low volume.

## Controls

- A single Settings button opens Listening, Mixer, Profiles, Appearance, Shortcuts and Find My Sound.
- Save five named profiles and choose a favorite. Optional Ctrl + Alt shortcuts can start the favorite, change volume or stop playback.
- Find My Sound offers guided A/B comparisons. Each preview requires a click. Individual ratings are discarded.
- New appearance options include true black, muted sage, text size and brightness, hover delay and a minimal player.

## Reliability and upgrades

- Stop signals the worker asynchronously. A delayed driver response leaves the controls responsive. Windows suspend still stops playback.
- Startup opt-outs and the existing single-instance behavior carry over. The new local preferences file is separate from the startup marker.
- Classic solo playback with unchanged settings matches the 1.2 reference sample for sample in the automated comparisons.

See [QA results](docs/QA-REPORT.md) for the test scope and [benchmarks](docs/BENCHMARKS.md) for memory and CPU costs.
