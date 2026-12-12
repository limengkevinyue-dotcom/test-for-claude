# OpenSPH Studio

A native Linux interface for the [OpenSPH](https://gitlab.com/sevecekp/sph)
simulation engine: pick a scenario, or drag your own asteroids, icy bodies,
iron bodies and planets into a sandbox, and watch the particles evolve in real
time. OpenSPH does all the physics; Studio is the interface and the renderer
around it.

![Asteroid collision](../docs/screenshots/asteroid-collision.jpg)

| | |
|---|---|
| ![Galaxy collision](../docs/screenshots/galaxy-collision.jpg) | ![Planet formation](../docs/screenshots/planet-formation.jpg) |

![Sandbox editor](../docs/screenshots/sandbox-editor.jpg)

It is not SpaceSim and contains nothing from it: it is an original interface
built on OpenSPH's MIT-licensed code, in the same style family (Dear ImGui
panels over an OpenGL particle view).

## What it does

- **Scenarios:** OpenSPH's eight built-in presets — asteroid collision,
  impact and reaccumulation, cratering, planetesimal merger, galaxy collision,
  accretion disk, planet formation and the solar system — with a particle
  count from 500 to 200,000 (500,000 for galaxies) and an optional duration.
- **Sandbox:** build your own scene. Drag an asteroid (basalt), icy body
  (water ice), iron body or planet (olivine, starts in hydrostatic
  equilibrium) from the palette into the 3D view, then:
  - drag a body to move it on the grid; **Shift**+drag moves it up and down,
    **Ctrl** snaps it to the grid;
  - drag the yellow handle to set its velocity (Shift: vertical part, Ctrl:
    0.5 km/s steps), or use **Aim at it** / **Orbit it** to send it at
    another body or put it on a circular orbit;
  - edit name, type, radius, position, velocity and spin in the properties
    panel; duplicate (Ctrl+D) or delete (Del); double-click to focus.

  While you edit, a point-mass gravity predictor draws every body's path and
  marks each impact with its time, speed and angle (0° head-on, 90° grazing);
  **Fit duration to impacts** sets the run length from them. **Run
  simulation** turns the scene into an OpenSPH job graph and runs it either
  as **Deformable (SPH)** — hydrodynamics with strength, fracture and
  self-gravity — or as **Rigid bodies**, where each body is a rigid aggregate
  of spheres in OpenSPH's N-body solver. Scenes can be saved to and opened
  from text files, and five examples are built in.
- **Replay:** every frame of a run is recorded (up to 768 MB, thinning older
  frames when full). Drag the timeline to scrub back, press Play to replay at
  a chosen speed, and Live to return to the running simulation.

  ![Replay following the impactor](../docs/screenshots/sandbox-replay.jpg)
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
  enters its next stage); optional auto-orbit; **Follow** keeps the camera
  on the centre of mass or on any single body as it moves.

## Controls

| Input | Action |
|---|---|
| Left drag | Orbit the camera |
| Right / middle drag | Pan |
| Scroll | Zoom |
| Enter | Launch the selected scenario, or run the sandbox scene |
| Drag from the palette | Sandbox: place a new object |
| Drag a body | Sandbox: move it (Shift: up/down, Ctrl: snap) |
| Drag the yellow handle | Sandbox: set velocity (Shift: vertical) |
| Double-click a body | Sandbox: focus the camera on it |
| Right-click a body | Sandbox: focus, stop, duplicate or delete |
| Del / Ctrl+D | Sandbox: delete / duplicate the selected body |
| Space | Pause / resume |
| Esc | Stop the run |
| F | Frame all particles (in the editor: frame the scene) |
| A | Toggle auto-frame |
| O | Toggle auto-orbit |
| Tab | Hide / show the interface |
| H | Show the controls |
| Ctrl+Q | Quit |

## Command line

```
opensph-studio [--scenario N] [--particles N] [--start] [--style glow|spheres]
               [--sandbox] [--scene FILE] [--example N]
               [--size WxH] [--screenshot FILE.ppm --after SECONDS]
```

`--sandbox` opens the editor, `--scene` opens a saved scene and `--example`
one of the built-in ones (0–4); with `--start` the scene runs immediately.

Scene files are plain text, one body per line, in SI units:

```
opensph-studio-scene 1
physics 0          # 0 deformable (SPH), 1 rigid bodies
particles 20000
duration 200       # seconds
# body kind radius[m] x y z[m] vx vy vz[m/s] spin[rev/day] name
body 0 50000 0 0 0 0 0 0 0 Target
body 0 15000 -400000 45961 0 5000 0 0 0 Impactor
```

Kinds: 0 asteroid, 1 icy body, 2 iron body, 3 planet.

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
| `src/main.cpp` | Window, Dear ImGui interface, input, colouring, replay timeline |
| `src/Editor.*` | Sandbox editor: palette, viewport handles, properties, predictions |
| `src/Scene.*` | Scene model, trajectory/impact predictor, scene files, examples |
| `src/Simulation.*` | Runs OpenSPH presets and sandbox scenes on a worker thread and publishes snapshots |
| `src/Ui.h` | Shared colours, fonts and widgets |
| `src/Renderer.*` | OpenGL renderer: starfield, particles, bloom, tone mapping |
| `src/Palette.h` | Colour maps |

## Notes

- How a sandbox scene becomes an OpenSPH run: each body is a material job
  (basalt, water ice, iron or olivine from OpenSPH's material library) feeding
  a monolithic body, optionally relaxed to hydrostatic equilibrium, then moved
  into place with its velocity and spin; the bodies are joined and run with
  OpenSPH's SPH solver (pressure, solid stress and self-gravity). Rigid-body
  runs convert the particles to solid spheres, one rigid aggregate per body,
  and use the N-body solver. Particles are shared out between bodies by
  volume (at least 300 each).
- The trajectory preview treats bodies as point masses and stops them at
  first contact; the real run includes everything the preview leaves out
  (deformation, fragments, tidal effects).
- Rigid-body runs use a fixed time step of 1/300 of the run length and
  resolve contacts between spheres, so they are slower per particle than
  they look; keep the particle count modest.
- OpenSPH's console log writer crashes on pure N-body runs (it reads
  neighbour statistics that only the SPH solvers produce), so Studio turns
  OpenSPH's console logging off; progress is shown in the interface instead.
- Without a GPU (e.g. under Xvfb with Mesa's software renderer) it runs at
  roughly 10–25 frames per second while a simulation is computing; with a
  GPU, rendering is not the bottleneck.
