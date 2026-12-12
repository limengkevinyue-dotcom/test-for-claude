# OpenSPH Studio

A native Linux interface for the [OpenSPH](https://gitlab.com/sevecekp/sph)
simulation engine: pick a scenario, launch it, and watch the particles evolve
in real time. OpenSPH does all the physics; Studio is the interface and the
renderer around it.

![Asteroid collision](../docs/screenshots/asteroid-collision.jpg)

| | |
|---|---|
| ![Galaxy collision](../docs/screenshots/galaxy-collision.jpg) | ![Planet formation](../docs/screenshots/planet-formation.jpg) |

It is not SpaceSim and contains nothing from it: it is an original interface
built on OpenSPH's MIT-licensed code, in the same style family (Dear ImGui
panels over an OpenGL particle view).

## What it does

- **Scenarios:** OpenSPH's eight built-in presets — asteroid collision,
  impact and reaccumulation, cratering, planetesimal merger, galaxy collision,
  accretion disk, planet formation and the solar system — with a particle
  count from 500 to 200,000 (500,000 for galaxies) and an optional duration.
- **Live view:** the simulation runs on a background thread; every time step
  is sent to the renderer, so you watch it as it computes. Pause, resume, stop
  and restart at any time.
- **Rendering:** two styles — *Glow* (additive sprites, for gas, galaxies and
  orbits) and *Solid spheres* (lit impostor spheres, for rocky bodies) — in an
  HDR pipeline with bloom, filmic tone mapping, a procedural starfield and a
  vignette.
- **Colour:** by velocity, density, damage, specific energy or body, with six
  colour maps, logarithmic scale and automatic or manual range, plus an
  on-screen legend.
- **Camera:** orbit, pan and zoom with the mouse; auto-frame keeps the
  particles in view as they move (and re-frames when a multi-stage scenario
  enters its next stage); optional auto-orbit and centre-of-mass tracking.

## Controls

| Input | Action |
|---|---|
| Left drag | Orbit the camera |
| Right / middle drag | Pan |
| Scroll | Zoom |
| Enter | Launch the selected scenario |
| Space | Pause / resume |
| Esc | Stop the run |
| F | Frame all particles |
| A | Toggle auto-frame |
| O | Toggle auto-orbit |
| Tab | Hide / show the interface |
| H | Show the controls |
| Ctrl+Q | Quit |

## Command line

```
opensph-studio [--scenario N] [--particles N] [--start] [--style glow|spheres]
               [--size WxH] [--screenshot FILE.ppm --after SECONDS]
```

`--screenshot` saves the window after the given number of seconds and exits;
it is how the screenshots above and the package tests were made.

## Building

Studio is built as part of the OpenSPH source tree so it links the same
`core` library; `packaging/build_deb.sh` does this. It needs GLFW, GLEW and
OpenGL 3.3, plus Dear ImGui v1.91.5 (fetched by the build script and linked
statically).

## Source layout

| File | Contents |
|---|---|
| `src/main.cpp` | Window, Dear ImGui interface, input, colouring |
| `src/Simulation.*` | Runs OpenSPH presets on a worker thread and publishes snapshots |
| `src/Renderer.*` | OpenGL renderer: starfield, particles, bloom, tone mapping |
| `src/Palette.h` | Colour maps |

## Notes

- OpenSPH's console log writer crashes on pure N-body runs (it reads
  neighbour statistics that only the SPH solvers produce), so Studio turns
  OpenSPH's console logging off; progress is shown in the interface instead.
- Without a GPU (e.g. under Xvfb with Mesa's software renderer) it runs at
  roughly 10–25 frames per second while a simulation is computing; with a
  GPU, rendering is not the bottleneck.
