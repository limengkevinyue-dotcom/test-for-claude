# spacesim_1.2.0_amd64.deb — OpenSPH and OpenSPH Studio for Linux

This builds **OpenSPH** (MIT licence, Pavel Ševeček,
<https://gitlab.com/sevecekp/sph>) and **OpenSPH Studio** (`studio/`, a
real-time Dear ImGui interface for it) from source and packages them as
`spacesim_1.2.0_amd64.deb` for Ubuntu 24.04 / Linux Mint 22 (amd64).

It is **not** a port of the commercial SpaceSim program in `extracted_msi/`.
SpaceSim's own code (~33,700 functions) is closed source, and decompiling it
was not feasible; OpenSPH is the open-source simulation engine by the same author.

## Build

```bash
sudo apt-get install -y build-essential cmake git pkg-config libwxgtk3.2-dev libtbb-dev libhdf5-dev libglfw3-dev libglew-dev dpkg-dev
```

```bash
packaging/build_deb.sh
```

OpenSPH is cloned into `_work/` at a pinned commit and Dear ImGui at tag
`v1.91.5`. Both are built with portable flags (`-march=x86-64-v2` instead of
upstream's `-march=native`), and the package is written to the repository root.

## Install

```bash
sudo apt install ./spacesim_1.2.0_amd64.deb
```

Commands installed:

| Command | What it is |
|---|---|
| `opensph-studio` (also `spacesim`) | Real-time interface: run a scenario or build your own in the sandbox, watch it, replay it ([details](../studio/README.md)) |
| `opensph` | OpenSPH's own node editor (wxWidgets) for building custom simulations |
| `opensph-cli` | Runs simulations set up in the GUI, without a display |
| `opensph-info` | Prints metadata of OpenSPH output files |

Two menu entries are added: "OpenSPH Studio" and "OpenSPH Editor".

## Verification (Ubuntu 24.04, 2026-12-12)

Built package (1.2.0): 3,557,408 bytes, SHA-256
`912a34acb88c56689e2bd16abd6de51e8ba1d6df8b1531bbfe22b862573efbfc`
(rebuilding gives a different hash because the changelog carries the build date).

- Installs with `apt`; all shared libraries resolve; no RUNPATH.
- No AVX instructions, so it runs on any x86-64-v2 CPU (SSE4.2, 2009 onward).
- `opensph` starts and shows its main window (tested under Xvfb).
- Clean-install test in a fresh `ubuntu:24.04` container (no build tools):
  installs with only runtime dependencies, runs the impact and N-body
  simulations, starts the GUI, runs the asteroid collision in OpenSPH Studio
  (rendered with Mesa's software OpenGL), opens the sandbox editor, runs a
  sandbox scene to the end with SPH and another as rigid bodies, rejects a
  malformed scene file, passes `desktop-file-validate`, and `apt purge`
  leaves no files behind (29/29 checks).
- `opensph-cli` and `opensph-info` run.
- lintian: only the placeholder maintainer address (`packager@localhost`)
  and missing man pages remain.

Upstream regression cases (`regression/` in the source), run with the
packaged build and with a build using upstream's own `-march=native` flags:

| Case | Packaged | Upstream flags |
|---|---|---|
| impact | PASS | PASS |
| nbody-merge | FAIL | FAIL |
| nbody-merge-or-bounce | FAIL | FAIL |
| nbody-bounce | FAIL | FAIL |
| rotation | runs (no reference) | runs (no reference) |

Both builds fail the same three N-body comparisons with the same errors, so the
failures are not caused by the packaging flags. Upstream had already disabled
these comparisons in its CI, and the N-body merge results vary from run to run
with thread scheduling (e.g. 438 vs 440 particles), so the reference files no
longer match.
