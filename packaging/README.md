# spacesim_1.0.0_amd64.deb — OpenSPH for Linux

This builds **OpenSPH** (MIT licence, Pavel Ševeček,
<https://gitlab.com/sevecekp/sph>) from source and packages it as
`spacesim_1.0.0_amd64.deb` for Ubuntu 24.04 / Linux Mint 22 (amd64).

It is **not** a port of the commercial SpaceSim program in `extracted_msi/`.
SpaceSim's own code (~33,700 functions) is closed source, and decompiling it
was not feasible; OpenSPH is the open-source simulation engine by the same author.

## Build

```bash
sudo apt-get install -y build-essential cmake git libwxgtk3.2-dev libtbb-dev libhdf5-dev dpkg-dev
```

```bash
packaging/build_deb.sh
```

The source is cloned into `_work/` at a pinned commit, built with portable
flags (`-march=x86-64-v2` instead of upstream's `-march=native`), and the
package is written to the repository root.

## Install

```bash
sudo apt install ./spacesim_1.0.0_amd64.deb
```

Commands installed:

| Command | What it is |
|---|---|
| `opensph` (also `spacesim`) | Graphical application |
| `opensph-cli` | Runs simulations set up in the GUI, without a display |
| `opensph-info` | Prints metadata of OpenSPH output files |

A desktop entry ("OpenSPH") is added to the application menu.

## Verification (Ubuntu 24.04, 2026-12-12)

Built package: 2,661,106 bytes, SHA-256
`5f3c29912318a7dae1bef2ff32c0760cf7ee63a7a9898f8bb21259b86b3989b9`
(rebuilding gives a different hash because the changelog carries the build date).

- Installs with `apt`; all shared libraries resolve; no RUNPATH.
- No AVX instructions, so it runs on any x86-64-v2 CPU (SSE4.2, 2009 onward).
- `opensph` starts and shows its main window (tested under Xvfb).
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
