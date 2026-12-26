# How Drift changed across three builds

Drift spends most of its time hidden behind a tray icon. That shaped two design goals from the start. Leave the computer free for other work, and give the listener control over every sound.

| Archived build | Main question | Executable | Generator state | PCM buffers |
|---|---|---:|---:|---:|
| 1.1 | Can seven sounds share a small playback engine? | 188 KiB | 364 bytes | 6 KiB |
| 1.2 | Can we cut CPU work and preserve the exact output? | 75 KiB | 364 bytes | 6 KiB |
| 1.3 | Can two sounds share the same output queue? | 106 KiB | 912 bytes | 6 KiB |

Executable size measures the file on disk. The last two columns describe parts of the running player. [Whole-process measurements](BENCHMARKS.md) include the tray, controls and other allocations.

## 1.1 · Give each sound a purpose

The seven choices cover different textures. A listener can start with the low rumble of brown noise, try the steady whir of a fan, or move a filter cutoff until a bright hiss feels softer.

A bank of recordings would have needed storage and loop points. Drift instead generates the next 16 milliseconds of sound when the output queue needs it. The fan uses filtered noise with a broad resonance around 165 Hz. The rain has no sudden thunder. Hovering explains each choice in words and leaves playback alone.

## 1.2 · Make a changed sample a test failure

Most listening time passes without anyone touching the controls. The 1.2 renderer took advantage of that. Once the settings settled, it updated independent filter states in parallel with SSE2 and kept the original addition order. Changes to tone or sound still used the general mixing path.

A benchmark measured the CPU milliseconds needed to generate one second of steady audio. The same seven sounds ran on the same logical processor in both version orders.

| Sound | 1.1 CPU ms/s | 1.2 CPU ms/s |
|---|---:|---:|
| Brown noise | 0.174 | 0.113 |
| Soft rain | 0.156 | 0.130 |
| Ocean | 0.200 | 0.148 |
| White noise | 0.139 | 0.078 |
| Pink noise | 0.243 | 0.156 |
| Steady fan | 0.217 | 0.174 |
| Filtered broadband | 0.165 | 0.096 |
| **Mean** | **0.185** | **0.128** |

That is about **31% less CPU time for steady generation**. Each version also rendered the same inputs from identical random seeds at 44.1 and 48 kHz. Across **33,339,600 samples**, the comparison found zero differences. The timing excludes Windows audio services and drivers.

The 1.2 build also switched to the Windows Universal C Runtime. File size fell from 188 to 75 KiB. The median idle private resident measurement moved only from 1,200 to 1,180 KiB, a small difference within ordinary launch variation.

## 1.3 · Keep a quiet fade audible

Sensitive Mode introduced a useful edge case. At the default 2% level, the volume control has just four half-point steps before silence. The longest sleep fade lasts fifteen minutes.

The earlier controller expressed its ten-second fade as an integer volume.

```c
if (ms < 10000) audible = (int)(level * ms / 10000);
```

Stretching that calculation to fifteen minutes would turn the final quarter of the fade into silence. At the starting level, that is **3 minutes and 45 seconds early**.

The worker now computes a fractional gain from the sleep deadline and interpolates it over each block. The slider can keep its half-point increments. The [device tests](../device_test.c) check the ten-second and fifteen-minute fades sample by sample, including the end of playback and cancellation.

The [mixer](../mixer.h) also gained a second independent generator. Both voices feed the same output queue and share one peak limiter. That added 548 bytes of generator state and zero extra output blocks. Classic solo comparisons against 1.2 matched all **41,227,200 samples** in the test.

## A tradeoff we kept

Steady blends used roughly 0.03–0.05% of one logical CPU. Interrupting both layers every 128 milliseconds kept many fading sounds active at once and reached 0.226%. Two more complex experiments reduced that case to about 0.188% and 0.139%. Both still missed the 0.1% target for that extreme workload.

The simpler implementation stayed. The [benchmark report](BENCHMARKS.md) separates the stress result from ordinary changes and steady playback.

## Evidence and scope

This retrospective draws on the three archived builds and their original audit notes. The 1.2 timing comparison is from the earlier paired runs. Later tests used a different benchmark configuration. The [1.3 QA report](QA-REPORT.md) links to raw results and explains what still needs a person and physical hardware.

The project owner set the listening defaults, resource priorities and review requirements. Coding agents assisted with implementation, testing and review.
