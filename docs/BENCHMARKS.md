# Drift 1.3 measurements

Benchmarks were taken on a Windows 11 x64 computer with 24 logical processors. The sound engine and worker ran without opening an audio output. The real audio driver, Windows audio engine, equipment and hardware latency are outside these numbers.

## Memory

| Measurement | 1.2 reference | 1.3 |
|---|---:|---:|
| Standalone executable | 75 KiB | 106 KiB |
| Generator state | 364 bytes | 912 bytes |
| Output sample buffers | 6 KiB | 6 KiB |
| Private resident RAM, fresh tray | 1,180 KiB | 1,268–1,328 KiB |
| Private resident RAM, tray with worker | 1,248–1,300 KiB | 1,324–1,376 KiB |
| Private resident RAM, initial controls | — | 1,336–1,392 KiB |
| Private resident RAM, minimal view after controls | — | 1,684–1,744 KiB |
| Private resident RAM, after all settings pages | — | 1,684–1,752 KiB |

The 1.3 range uses the regular and stress builds of the silent UI test with release flags. The 1.2 idle figure is the prior isolated release median. The two harnesses differ, so the size comparison is approximate. The additional generator state is 548 bytes. Both voices render directly to the output blocks. The player has no continuously running audio worker while stopped.

Private resident memory counts pages currently in RAM that belong to this process. In the regular run the initial tray had 1,852 KiB of private committed memory and 11,876 KiB of total resident memory including shared libraries. The full controls reached 16,692 KiB including shared libraries. Windows tools can display any of these measures. Debug and AddressSanitizer memory figures are excluded.

## Audio generation CPU

The table reports the portion of **one logical processor** used by the rendering thread. Each scenario ran for 30 simulated seconds to warm up, followed by three 300-second segments. The test pins its own thread to logical processor 4, uses 48 kHz mono in blocks of 768 frames and samples the result of every block. The app itself uses normal Windows scheduling.

| Scenario | One logical CPU | Share across 24 |
|---|---:|---:|
| 1.2 solo, seven sounds | 0.00868–0.01736% | 0.00036–0.00072% |
| 1.3 solo, seven sounds | 0.00868–0.01562% | 0.00036–0.00065% |
| 1.3 steady blend, 21 pairs | 0.03125–0.05208% | 0.00130–0.00217% |
| Solo changing every 2.992 s | 0.05035% | 0.00210% |
| One layer changing every 2.992 s | 0.06771% | 0.00282% |
| Both layers changing every 2.992 s | 0.09375% | 0.00391% |
| Both layers, tone, balance and movement changing every 128 ms | 0.22569% | 0.00940% |

These are the final comparison pass values. Windows CPU time has coarse resolution. Repeated passes in reversed version and scenario order placed the steady pair maximum near 0.054% and rapid interruptions near 0.224%. Small solo timing differences are within the variation observed.

**Exception to the 0.1% target.** Repeatedly interrupting both three-second transitions every 128 ms keeps many outgoing sounds active. Two experimental optimizations lowered that case to about 0.188% and 0.139% of one logical CPU. Neither reached the target. The release retains the simpler renderer. All tested steady mixes and changes near the end of a three-second fade met the target.

## Whole process

Two real-time silent runs cycled the seven sounds and a blend for six seconds each. Windows recorded 46.875 ms of process CPU time over 48.094 seconds and 31.250 ms over 48.062 seconds. That is 0.0650–0.0975% of one logical processor or 0.00271–0.00406% across 24. This includes the simulated worker, tray and controls logic. Both are short samples with coarse timing resolution. The accelerated eight-hour run checks stability instead of real-time CPU cost.

## Reproduce

Use the [silent tests](QA-REPORT.md). For the side-by-side comparison, supply an extracted 1.2 source folder. Omit the last argument to let Windows choose the logical processor.

```powershell
.\compare\benchmark.cmd "..\v1.2\Drift-source" . 4
.\build\ui_test.exe --timing
```

[Raw rendering measurements](measurements.txt) include each sound, pair, elapsed time per pass and checksums.
