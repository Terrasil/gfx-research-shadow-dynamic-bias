# gfx-research-shadow-dynamic-bias

[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C.svg)](https://en.cppreference.com/w/cpp/20)
[![OpenGL 4.6](https://img.shields.io/badge/OpenGL-4.6-5586A4.svg)](https://www.opengl.org/)
[![CMake](https://img.shields.io/badge/CMake-3.25%2B-064F8C.svg)](https://cmake.org/)

A deferred shadow renderer that computes a depth bias for each visible pixel and shadow-map tap. It tests how closely a single pass preserves contact compared with a constant bias and a screen-space contact pass.

[Scenes](#scenes) · [Method](#method) · [Build](#build) · [Controls](#controls) · [Experiments](#experiments) · [References](#references)

| Arch Valley | Temple Steps |
|:---:|:---:|
| [![A stone viaduct casts shadows across a valley.](docs/arch-valley-wide.webp)](docs/arch-valley-wide.webp) | [![Stone columns and the staircase of a temple.](docs/temple-steps-wide.webp)](docs/temple-steps-wide.webp) |
| Inspect the shadow at the foot of the bridge pier. | Check the column bases and the edges of the steps. |

Select either render to open the full 3840 × 2160 image.

## Proposed method (v0.3.4)

**Adaptive Dynamic Bias (proposed)** is the default native-viewer method. It retains the visibility target of Surface Complete and reduces candidate work through conservative triangle-cell overlap, depth-ordered lists, per-cell minimum depth, a verified shadow-map seed and adaptive FP32/FP64 predicates. It requires no SSCS. The proposed and complete methods use identical anchored filters; these are not classical PCSS. See [Adaptive study](docs/ADAPTIVE_STUDY.md).

Use **Surface complete | Adaptive (proposed)** for a visual comparison. Use **Tests > Adaptive performance (1600 x 900, 16 cases)** for matched GPU timings. The report exports `adaptive_paired.csv` and `coverage_cost.csv` in addition to the historical metrics.

## Surface alignment study (historical v0.3.0–0.3.3)

Three experimental, parameter-free surface reconstruction variants are now available in the native application: `surface`, `surface-curved` and `surface-bounded`. They use signed depth corrections per visible receiver and tap, with hard shadows, PCF, PCSS and optional NDC warp. They do not use SSCS. The previous `dynamic` method remains a baseline; the figures below are historical renders, not evidence for the new variants.

**v0.3.3 filtered correction:** Surface complete retains the v0.3.2 hard path. Its filtered modes now originate at the real receiver instead of extending the receiver triangle into its neighbors. Select **PCF-style (anchored 3x3)** or **PCSS alternative (angular disk)**; the latter is direct geometric angular sampling, not classical PCSS. Historical methods still use the original PCF/PCSS. See [Surface study](docs/SURFACE_STUDY.md) for definitions, regression results and timing limitations.

**v0.3.2 correction:** select **Surface complete** (the v0.3.2 default). The previous **Surface normal (3x3)** can miss blockers that are not represented in its nine shadow texels. Surface complete uses the same conservative projected geometry bins as **Geometry coverage (control)**, with a tighter 512×512 grid and conservative FP32 candidate rejection before FP64 triangle coverage and depth confirmation. It requires no SSCS. The control and historical methods remain available. This is a geometry-assisted visibility query, not a pure scalar bias; its native GPU cost must be measured. Use the the individual Geometry coverage and Surface complete methods, then see [Surface study](docs/SURFACE_STUDY.md).


Start with **Tests > Surface alignment study > Surface alignment smoke (16 cases)**. Then run the contact scenes (32 cases) and full terrain study (256 cases). The [research protocol](docs/SURFACE_STUDY.md) describes the equations, reference metrics, run commands, limitations and initial validation. `Run_Surface_Study.ps1` runs a selected profile and creates a results ZIP.

## Scenes

In **Scene** select **Figure scene** and choose *Arch valley* or *Temple steps*. In **Camera** use **Overview** or **Contact**. Return to *Original terrain* for the regular controls. All visible geometry in these two presets is generated from triangles. The distant sky is a backdrop.

Each view includes the hard-shadow ray reference, constant bias, slope bias, Receiver, Footprint, Full, Selective and Dynamic (`dynamic`). PCF radius is zero. Each method has a shaded view and a visibility view. In `*-excluded.png`, black identifies a matched receiver and white marks every excluded pixel, including background. Apply this mask to every method in the corresponding view if comparing the reference. The counts in `frames.csv` describe the receiver match and do not measure error in the algorithm. The script writes into a new subdirectory under `results/gallery`.

### Export

Run either command in PowerShell from the project root after building. The script defaults to 3840 × 2160. Use `-Width 1920` for a quick check or `-Exe` to select another executable.

```powershell
.\export_gallery.ps1
.\out\build\gfx-research-shadow-dynamic-bias.exe --gallery --gallery-width=3840 --results results
```

## Method

After camera rasterization, a full-screen fragment shader reads the G-buffer and the light map. Each receiver is projected into the light's normalized device coordinates (NDC). The shader selects a texel in warped coordinates, then maps its center back to the original light plane.

```math
w(p)=\frac{(1+\alpha)p}{1+\alpha|p|},\qquad
w^{-1}(q)=\frac{q}{1+\alpha-\alpha|q|}.
```

For displacement $d=p_t-p_r$, let $R=g_r\cdot d$ and $C=g_{c,t}\cdot d$ be the receiver and caster depth changes. A tap contributes shadow if

```math
z_r+R-z_t > sB_N+T_t+\max(0,R-C).
```

The scaled numerical floor $sB_N+T_t$ accounts for quantization and finite precision. The last term requires separation at both ends of the actual displacement. Dynamic reads the signed caster gradient at each tap. The older `full` control adds a footprint and a center-gradient mismatch allowance. Each mode can use one tap or nine taps.

The `dynamic` path runs before lighting without a contact trace. A screen-space trace can still recover geometry absent from the shadow map. Compare the missed contacts and false shadows in each complete view before disabling the pass. See [implementation details](docs/IMPLEMENTATION.md).

## Build

Use CMake 3.25 or newer, a C++20 compiler, Ninja, Python 3.10 or newer and a desktop OpenGL 4.6 driver. CMake detects a sibling `gfx-research-base` checkout and downloads missing dependencies into its `thirdparty` directory.

```powershell
python -m pip install jinja2
cmake -S . -B out/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build out/build --parallel
ctest --test-dir out/build --output-on-failure
.\out\build\gfx-research-shadow-dynamic-bias.exe
```

Run these commands from the repository root. For a different Base location, pass `-DGFX_RESEARCH_BASE_LOCAL_PATH=path/to/gfx-research-base` at configuration time. On Linux, launch `./out/build/gfx-research-shadow-dynamic-bias`.

## Controls

Select **Shadow** and choose **Constant + contact shadows | Dynamic**. The left side uses the default constant bias with a 16-step contact pass. The right side uses Dynamic alone. Select **Camera > Contact** for a close view. Toggle **Left contact shadows** to isolate the extra pass. Set **Baseline parameter** to `0.003` for the calibrated comparison on the opening page of the paper. The **Bias magnitude** view displays the center-tap allowance. The split-screen contact pass is disabled during timing.

In **Tests**, choose **Dynamic vs contact shadows (192 cases)** to run the untimed comparison. The other raster profiles also collect timestamp samples.

## Experiments

### Per-pixel bias and contact shadows

Use a fresh output directory for each run. The post profile measures quality on 192 combinations of terrain, camera, map resolution, light elevation, NDC warp and filtering. The paired gallery exports 180 PNGs in six 4K views. The ordinary gallery exports 68 PNGs.

```powershell
python -m pip install numpy Pillow
.\out\build\gfx-research-shadow-dynamic-bias.exe --raster-study=post --results results/post
python tests/post_report.py results/post
.\out\build\gfx-research-shadow-dynamic-bias.exe --gallery --gallery-width=3840 --contact-check --results results/paired
$run = Get-ChildItem results/paired/gallery -Directory -Filter 'contact-*' | Sort-Object LastWriteTime -Descending | Select-Object -First 1
python tests/contact_report.py $run.FullName results/contacts
```

The terrain summary is `results/post/post_summary.csv`. In `contacts.csv`, `junction` identifies the fixed windows and `frame` covers all matched pixels. In `paired_contacts.csv`, `restored` and `lost` compare Dynamic alone against the stated baseline on the same near-blocker mask. The `-sscs` suffix identifies a second pass. These measurements contain no hardware timing claims.

### Raster controls and timing

```powershell
.\out\build\gfx-research-shadow-dynamic-bias.exe --raster-study=smoke --results results/raster-smoke
python tools/analyze_raster.py results/raster-smoke
.\out\build\gfx-research-shadow-dynamic-bias.exe --raster-study=paper --results results/raster-paper
python tools/analyze_raster.py results/raster-paper
```

Use `quick` for 512² maps and two camera views. The paper profile covers four terrains, 1024² and 2048² maps, NDC 0 and 8, two sun elevations, and one tap or 3 × 3 PCF. The ramp calibrates constant, slope-scale and receiver-plane controls as well as the adaptive modes. Hills, terraces and the ridge are held out. For PCF, the error rates use a 0.5 mask threshold.

| Output | Contents |
|---|---|
| `raster_quality.csv` | Raw class counts and pixels excluded during camera-ray matching |
| `raster_calibration.csv` | Ramp calibration by balanced false- and missed-shadow error |
| `raster_held_out.csv` | False-shadow, missed-shadow and missed-contact rates for frozen parameters |
| `raster_timing.csv` | GPU elapsed time for the visibility pass on a prepared raster map |

The calibrated variants can move false-shadow and missed-shadow rates in opposite directions. Report both rates and the contact subset.

## References

1. Timo Aila and Samuli Laine. [Alias-Free Shadow Maps](https://doi.org/10.2312/EGWR/EGSR04/161-166). Eurographics Symposium on Rendering, 2004.
2. Lance Williams. [Casting Curved Shadows on Curved Surfaces](https://doi.org/10.1145/965139.807402). SIGGRAPH, 1978.
