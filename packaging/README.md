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
