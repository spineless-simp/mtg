# SDL input and renderer feasibility

From the project root run

```sh
g++ -O2 -std=c++17 research/render/probe.cpp $(pkg-config --cflags --libs sdl3) -o /tmp/mtg-render-probe
SDL_VIDEODRIVER=dummy /tmp/mtg-render-probe
/tmp/mtg-render-probe
```

The last command needs access to the desktop. The sandbox alone reported “No available video device”. Both successful runs used SDL 3.4.20 on CachyOS x86-64, Ryzen AI 9 HX 370. The desktop run reported Wayland, OpenGL 4.6, AMD Radeon 890M Graphics (radeonsi, strix1, ACO, DRM 3.64, 7.3.6-3-cachyos), Mesa 26.3.1-arch3.5 from the active context.

Both runs saw zero physical gamepads and passed SDL virtual gamepad checks for south button down/up, left stick excursion/return, matching controller IDs and button state. Real hardware and application bindings need separate testing.

Each sample timed event pumping, clear, 60 moving filled and outlined rectangles, a synchronous one-pixel readback and hidden window presentation. The first 30 frames were discarded and nearest-rank percentiles computed on the next 240 frames. Values in milliseconds.

| Backend | Resolution | Mean | p95 | p99 | Worst |
| --- | --- | ---: | ---: | ---: | ---: |
| Wayland OpenGL | 1280×800 | 0.207 | 0.790 | 1.215 | 1.252 |
| Wayland OpenGL | 1920×1080 | 0.330 | 1.034 | 1.381 | 1.465 |
| Dummy software | 1280×800 | 0.652 | 0.997 | 1.209 | 1.341 |
| Dummy software | 1920×1080 | 0.853 | 1.320 | 1.665 | 1.697 |

This measures a small rendering workload. Hidden windows omit visible compositor pacing, and the test excludes client rendering, card textures, UI and rules. The P1 client capture and P6 release benchmark are separate requirements.
