# Metal optimization validation

Tested on Apple M5 Pro. Baseline driver was commit 43a3dcf. The benchmark uses tools/bugtest/test_gpu_perf.c with its optimized sampling path, 1,024 textured triangles, warmup, then explicit GPU completion for each measured picture. Two runs per binary supply 128 samples per scale. These timings measure a synthetic renderer workload, not whole-game FPS. Other machine activity caused run-to-run variance; both runs improved at every scale.

| Render scale | Before median, ms | After median, ms |
| --- | ---: | ---: |
| 1 | 2.567 | 1.763 |
| 6 | 3.703 | 2.214 |
| 12 | 6.328 | 4.805 |

Changes reuse upload/vertex buffers only after GPU completion, cap retained buffers, reuse full-clear encoders, and cache bindings within each encoder. Offline shader compilation removes source compilation at release startup, while pipeline specialization still happens on the player's GPU.

Eight-second full-game CPU samples before and after show substantial time in game packet processing and GteResolvePrecise. Changing graphics APIs does not remove those CPU costs. No claim of a universal Mac FPS target follows from this test.

Validation: the optimized compiled-library renderer preserves all 512 previous Metal color/depth hashes, including under Metal API Validation. Full native Metal suites cover palettes, blends, occlusion, mesh holes, Box/Adaptive presentation and texture updates. A moving race completed five Metal/OpenGL switches with recording. Universal release packaging is checked for arm64/x86_64, the compiled library and code signing. Apple Silicon runtime was tested; Intel runtime requires an Intel Mac.

Raw measurements and CPU samples are in the local ignored build/metal-opt directory. The committed benchmark remains available for future hardware comparisons. See RENDER_BACKENDS.md for build options.

## Stutter during play

A player saw stutters in races on an M3 Max MacBook Pro with 0.0.10. Hidden runs on an M5 Pro with a simulated 120 Hz display (three pictures queued as Core Animation does, each refresh logging the moment of the motion it shows) at 3456x2234 found three causes:

- **Uneven motion.** Pictures between the game's frames were drawn for the moment their drawing started, which varies with the game's work and the wait for the display. `PsxFrameStart`, `PsxPictureTime` and the steady clock in `platform/psx/libetc.c` now give each VSync picture a moment one refresh after the last one's.
- **A full GPU.** Uncapped, the Mac default, drew about 500 pictures a second and kept the GPU 97% busy, though macOS shows only one a refresh. The Mac default is now VSync; a settings file from before the change is moved to it once (`frame_rate_chosen`).
- **Pipelines made during play.** With no system shader cache, as on a first run, each game pipeline took 23 to 38 ms, one of them in the race. They are now all made at startup, 35 to 45 ms together.

| Arcade race, 26 s, simulated 120 Hz | Step error, RMS | Step error, 99% within | GPU busy |
| --- | ---: | ---: | ---: |
| Uncapped, before | 1.72 ms | 4.37 ms | 97% |
| VSync, before | 2.70 ms | 6.57 ms | 64% |
| VSync, after | 0.17 ms | 0.21 ms | 58% |

The step error is how far the motion between two refreshes is from the 8.33 ms it should be. The simulation does not include the system's compositor, and an M3 Max was not tested. `tools/bugtest/test_link_timing.c` checks the steps from 60 to 240 Hz.
