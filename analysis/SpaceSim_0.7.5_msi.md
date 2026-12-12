# SpaceSim 0.7.5 MSI analysis

Static analysis only; nothing was executed. The extracted files are in
`extracted_msi/`; `SpaceSim.pdb` and `assets.data` exceed GitHub's 100 MB file
limit and are stored with Git LFS (`git lfs pull` to fetch them). To re-create
them from the installer:

```bash
msiextract -C extracted_msi SpaceSim_0.7.5.msi
```

## Package

| Field | Value |
|---|---|
| File | `SpaceSim_0.7.5.msi` |
| Size | 126,099,456 bytes |
| SHA-256 | `1dea785de02e49d213fb6f1657f16ba8f21a293f6a06030ddd256a78db22576e` |
| Title / author | SpaceSim / Pavel Ševeček |
| Platform | x64, language 1033 (en-US) |
| Last saved | 2025-01-24 21:44:56 |

The MSI has one embedded cabinet (`_192B4662A656D0EACAE97C3D8A771989`,
14 files). `msiextract` unpacks it directly; listing and extracting it
separately with `cabextract` 1.11 gave identical files (SHA-256 match).

The custom actions are only the stock Visual Studio installer ones
(`DIRCA_TARGETDIR`, `ERRCA_UIANDADVERTISED`, `VSDCA_FolderForm_AllUsers`).
The only `Binary` stream other than the installer UI bitmaps is a JPEG banner.

## Extracted files

| File | Size | Type | Signed | SHA-256 |
|---|---|---|---|---|
| SpaceSim.exe | 17,802,240 | PE32+ GUI, x64 — main program | no | `e15a5d3cf9522cc722dad4237b84f4e2096e60a2ab03eb2e769f61210171600e` |
| SpaceSim.pdb | 143,110,144 | MSVC program database 7.00 | — | `e440ca2a5ce0c9c45c1964d2f5557a9d8f6b53054a328046cde4dc62d00c0bdd` |
| assets.data | 138,957,936 | custom `PACK` archive (game data) | — | `b11744fc69d355036f7d5d8dd44d9a40738dbfb72408a318073e8ba282ef6704` |
| icon.ico | 819,262 | 256×256 icon | — | `f7aa8b807501915d77e00fc7b644575f717d4607985b2b34f7a64341dd471a6e` |
| msdfgl.dll | 666,624 | PE32+ DLL — OpenGL text rendering | no | `69b46efacd2f4b8e6f9e4be1110890adc50c0debeed824bb586ea7af487ce043` |
| MSVCP140.dll | 575,592 | PE32+ DLL — MSVC C++ runtime | yes | `9057d39b36b6c7d054865ee2bf9cde7a490fe3b01ec4e82514687e24f576269f` |
| lua51.dll | 542,208 | PE32+ DLL — LuaJIT 2.1 | no | `99bb86af7a5867b5c5e05beecf716d0c1651dc28d876d8a0300ea408059d7ab2` |
| glew32.dll | 422,912 | PE32+ DLL — GLEW | no | `eabb3dfec3a95f0282f10f5ba4b633e681aa5aff19995cad069e6e954a9cea12` |
| tbb12.dll | 319,616 | PE32+ DLL — Intel oneTBB | yes | `bd1a76d99bb3e9fe08643a98b11ed1eebcb2b6b7b6da60d01925a52077e9a00a` |
| MSVCP140_2.dll | 267,880 | PE32+ DLL — MSVC C++ runtime | yes | `89e2e9a163165e20c540f9adea081e927ddfe4a556547b0f45f11586d4cce165` |
| VCRUNTIME140.dll | 120,432 | PE32+ DLL — MSVC runtime | yes | `da72e6677bd1bcd01c453c1998aaa19aeaf6659f4774cf6848409da8232a95b2` |
| VCRUNTIME140_1.dll | 49,744 | PE32+ DLL — MSVC runtime | yes | `26e470b29bed3d873e0c328186e53f95e9edbfe0b0fd0cda44743a0b1a04a828` |
| libgwavi.dll | 23,552 | PE32+ DLL — AVI writer | no | `6045d5532098d535f59f4256381ceceb52d2d04cfba7dfd2e123dbfc40da9e44` |
| api-ms-win-crt-environment-l1-1-0.dll | 19,136 | PE32+ DLL — UCRT API set | yes | `8d9d3e905d072c4465e4787dd5bd843d3a5dd5ac5ad9d7f232032b25facc82ab` |

## Runtime / language of SpaceSim.exe

**Native C++ compiled with MSVC (Visual Studio 2022), with embedded LuaJIT scripting.**

- **Not .NET:** no CLR (COM descriptor) header; no `mscoree.dll` / `_CorExeMain`.
- **Not Electron / Node:** no Chromium or Node runtime; 17.8 MB single native exe.
- **Not Python:** no Python DLL, `PyInit_` symbols, or PyInstaller archive.
- **Toolchain:** linker 14.42; Rich header shows `Utc1900_LTCG_CPP` build 34436
  (219 objects, link-time code generation) — VS 2022 17.12. Dynamically linked
  MSVC runtime (`msvcp140*`, `vcruntime140*`, UCRT API sets).
- **Build path:** `D:\projects\spacesim\build\Release\SpaceSim.pdb`.
- **Libraries seen:** OpenGL + GLEW + GLFW, Dear ImGui (`externals\imgui`),
  nlohmann/json, stb_image, oneTBB, msdfgl, libgwavi, LuaJIT (`lua51.dll`).
- **Networking (inferred):** imports `ws2_32`, `wldap32`, `crypt32`,
  `normaliz`, `bcrypt` — the usual footprint of statically linked libcurl;
  no curl version string was found to confirm it.

## Tools used

msitools 0.103 (`msiextract`, `msiinfo`), cabextract 1.11, radare2 5.5.0
(`rabin2`, `r2`), `file`, `strings`, `sha256sum`.
