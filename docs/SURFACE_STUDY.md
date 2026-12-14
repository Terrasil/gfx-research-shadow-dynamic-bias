# Surface alignment: v0.3.3 research pilot

## Hypothesis

A shadow tap records a depth at a discrete light-space location. The visible receiver is generally not at the same location. Instead of applying an arbitrary positive depth offset, reconstruct both local surfaces at the intended continuous tap position and use a small numerical tolerance. The signed reconstruction can move either depth toward or away from the light. The final depth comparison still preserves distinct occluders when the reconstructed separation is positive beyond the uncertainty allowance.

This is a hypothesis, not a proof of a generally correct shadow reconstruction. A single-layer map cannot recover an occluder absent from its sampled representation. The raster G-buffer does not contain all off-camera geometry. A neighboring triangle may not cover the target location; interpolating unrelated gradients can fail at silhouettes, discontinuities and curved surfaces.

## Candidate methods

Let r be the receiver light-plane coordinate, c the inverse-warped texel center, and q the intended continuous tap coordinate. Depth increases away from the light. The maps store z_r, z_c, receiver gradient g_r and caster gradient g_c. All gradients and displacements are in the same unwarped normalized coordinates.

- `surface`: evaluate z_r(q) = z_r + g_r·(q-r), z_c(q) = z_c + g_c·(q-c). Shadow iff their difference exceeds the automatic numerical allowance. This is signed plane transport, not a spatial filter or additional contact pass.
- `surface-curved`: approximate a linearly varying gradient along the r-to-c segment. Set d=c-r, t_r=clamp(dot(q-r,d)/dot(d,d),0,1), t_c=clamp(-dot(q-c,d)/dot(d,d),0,1). Add 0.5 t_r (g_c-g_r)·(q-r) and 0.5 t_c (g_r-g_c)·(q-c) to the respective reconstructed depths. If d is zero, use zero corrections. For points along a shared quadratic surface segment this exactly integrates a linear gradient; that assumption is not generally justified at distinct surfaces.
- `surface-bounded`: same reconstruction, plus a nonnegative curvature uncertainty estimate of 0.5[t_r |g_c-g_r|·|q-r| + t_c |g_c-g_r|·|q-c|]. This is a conservative allowance relative to the curvature model, not a proved bound on arbitrary geometry. It can sacrifice valid shadows. Included as an ablation.

All three methods automatically estimate numerical tolerance using D24 quantization, projection error, gradient error of the receiver and arithmetic error. The caster gradient is float32 and the estimate is not a formal end-to-end interval-arithmetic proof. If the reconstructed depth leaves the valid range, fall back to the existing receiver-plane numerical test. No manually adjustable bias is used by these three methods. No new texture, temporal history, SSCS, ray marching or extra visibility pass is introduced. The existing light pass already stores signed caster gradients.

The `dynamic` method is retained as the historical endpoint-separation control. All existing research profiles and the historical browser viewer remain available; the new experiments run in the native application. The browser viewer is not updated for the new variants.

## Filter modes

| Mode in CSV `pcf_radius` | Meaning |
|---|---|
| 0 | Hard, one tap |
| 1 | Fixed 3×3 PCF |
| 2 | PCSS pilot, variable disk filter, no fixed minimum |
| 3 | Same PCSS with a minimum one-texel footprint |

NDC warp 0 is identity, 8 is the experimental warp. The `pcf_radius` column retains its historical name, but values 2/3 are mode codes, not radii. PCSS inherently contains a variable-width visibility filter, so mode 2 is not literally PCSS without filtering. Directional-light PCSS uses a 25-tap blocker search over a 4-texel reach and a 13-tap disk pattern. It estimates penumbra width from blocker-receiver separation and the fixed 0.266° angular radius. It uses the same candidate comparison in both stages. This is a controlled pilot PCSS implementation rather than the production PCSS in Tale Engine.

## Experimental protocol

Run in the existing desktop application, in Release, without vsync. Keep the same GPU/driver and settings across methods. Each case rotates method order and measures only the visibility shader on prepared buffers. GPU timestamps exclude geometry, shadow-map creation, reference ray tracing, readback and screenshot output. The reference rays are evaluation only.

- `surface-smoke`: 16 cases; Ridge, 256² and 512², 320×180, overview, sun elevation 18°, NDC 0/8, all four filters; 3 timings per arm.
- `surface-contacts`: 32 cases; Arch Valley and Temple Steps, 2048², 640×360, wide/contact camera, scene-specific fixed sun, NDC 0/8, all filters; 12 timings per arm.
- `surface-full`: 256 cases; 4 terrains, two map resolutions (1024², 2048²), two elevations (18°, 38°), two views, two warp settings, four filters, 640×360; 12 timings per arm.

In v0.3.4 each compares 15 arms (including Adaptive Dynamic Bias): constant (two frozen values), slope, receiver plane, numeric, footprint, full, historical Dynamic, the three original Surface candidates, Surface normal, Geometry coverage and Surface complete. Parameters remain frozen across all scenes. Ramp is marked calibration for compatibility, but no parameter is fitted by these profiles. All other scenes are held out. No SSCS is enabled for any arm in these new profiles.

Reference classification uses the central hard ray; a near blocker is within 0.25 m. For PCF/PCSS, binary classification errors relative to a hard ray are only a diagnostic proxy, not a soft-shadow quality metric. PCSS also receives an independent approximation from 16 deterministic equal-area angular-disk rays; report continuous shadow-mask MAE, RMSE and near-blocker MAE. This reference has finite sampling error; a larger reference sample count is advisable for publication-quality claims. Matched and excluded pixels are reported. Exported PGM masks use the same camera and pixel coordinates as the ray reference (category PGM maxval 4: 0 excluded, 2 lit, 3 shadow, 4 near blocker). Soft-reference PGM maxval 255.

## Run (Windows PowerShell)

From the project directory, after the regular CMake build:

```powershell
.\Run_Surface_Study.ps1 -Profile smoke
.\Run_Surface_Study.ps1 -Profile contacts
.\Run_Surface_Study.ps1 -Profile full
```

If using CLion, pass the actual executable path with `-Exe .\cmake-build-release\gfx-research-shadow-dynamic-bias.exe`. Alternatively choose the three buttons in **Tests > Surface alignment study**. To validate a GUI run: `python tests/surface_report.py path/to/run`. Send the whole results directory as a ZIP; the PowerShell script automatically creates one. The report script validates completeness, then groups by filter, warp and split. Undefined rates (e.g. zero contact samples) are blank, not zero. Raw counts and individual timings are retained. The CSV `surface_summary.csv` uses fractional rates, not percentages.

## Initial verification (not publication evidence)

The dependency-free C++20 target was compiled in Release (GCC 14.2). Reference tests, affine and quadratic fixtures passed. All 24 GLSL variants compiled and linked on Mesa llvmpipe with an overridden GL 4.6 context; 144 synthetic fragment-execution tests passed for the new methods across three warp strengths and four filter modes. This is software OpenGL, not native GPU performance evidence. The full desktop application and the new raster study orchestration have not been built or executed in the current environment. Windows/driver validation is required. The CPU-only benchmark uses ray-sampled shadow maps and only hard/PCF; its historical contact definition differs from the new raster near-blocker definition.

A small CPU pilot (Ridge, 128×96, 256², warp 8, hard shadows) is included in `results/verification/surface-pilot`. This test is intentionally low resolution and exploratory. Surface and Surface-curved produce many more false shadows than historical Dynamic; Surface-bounded is closer to Dynamic. No superiority or novelty claim is established. Use the new matched raster profiles to assess quality and performance before revising the publication.

## v0.3.1: coverage-aware normal correction

The original curvature heuristic blends receiver and caster gradients even across unrelated primitives. A normal defines a plane, not its finite triangle footprint. Extrapolation across boundaries can create false occluders and miss real ones.

The native shadow map now uses its previously unused float32 alpha channel for a one-based caster primitive ID. The receiver error attachment uses its second channel for the receiver ID (RG32F). Both IDs refer to the same triangle ordering and are exact up to the float32 integer limit. The G-buffer already carries the receiver geometric normal as its projected depth gradient; this is not a shading normal map.

- `surface-normal`: evaluate the receiver plane at the intended continuous unwarped sample coordinate. The stored float vertex positions provide a higher-precision equivalent of the normal-plane equation, including at grazing angles. Gather at most nine distinct caster IDs from the surrounding 3×3 texels. Skip the originating receiver triangle and test each remaining candidate's projected triangle coverage before evaluating its depth at the same coordinate. Compare the nearest depth with the receiver using a numerical allowance only. This avoids extrapolation of a caster plane beyond its triangle. A blocker missing from all nine candidate texels cannot be recovered.
- `coverage`: analytical geometry-query control. Build conservative AABB bins (128×128 in unwarped light NDC) from every projected triangle. Test coverage and depth of every candidate in the query bin. Unlike `surface-normal`, this can recover an unsampled triangle, but it is no longer a depth-map-only correction. It is not SSCS or screen-space ray marching.

Both paths reuse the existing texture channels, but require three additional SSBOs (projected vertices, bin offsets and bin indices). They use FP64 for plane/coverage evaluation; cost on consumer GPUs is unknown. The native implementation currently builds/uploads the geometry data whenever the shadow map is rebuilt, regardless of selected method. The existing per-pass GPU timestamps exclude this build/upload cost, so do not claim end-to-end performance improvement from these timestamps alone. Neither method guarantees zero errors under finite precision, outside the light volume, or under finite PCF/PCSS sampling. The new methods are not exposed in the historical CPU-reference viewer or CPU-only benchmark.

For investigation in the GUI, switch Display between Shaded, Visibility mask, Base lighting (no shadows), and Geometric normals (reconstructed). The last view reconstructs the normal from the stored light-space gradient for valid receivers; invalid/back-facing receivers appear gray. If rings remain in base lighting, they are not generated by the shadow visibility pass.

### v0.3.1 verification

The CPU-only Release build and CTest passed. Mesa llvmpipe compiled and linked all 28 visibility variants plus scene, light-map and display pipelines. Synthetic GLSL execution: 144 previous affine tests and 192 new geometry tests (coplanar distinct triangles, true blockers, off-target caster planes, and blockers absent from sampled IDs; two slope signs, three warp strengths, four filter modes). The unsampled-blocker fixture deliberately expects the local candidate method to miss and the geometry control to find the blocker. These tests are not full-scene native GPU tests. Rebuild the desktop application on Windows and start with smoke; compare the new methods against the retained old methods at identical camera and map settings.


## v0.3.2: complete local candidate coverage

The 3×3 candidate gathering in v0.3.1 can miss an occluder even when it projects over the exact receiver coordinate: no texel center in the local neighborhood necessarily belongs to that triangle. This is a candidate-coverage error, not a remaining constant-bias tuning problem. Surface complete uses the conservative triangle-AABB bins for all taps, including the PCSS blocker search. The same geometry buffer and receiver primitive ID are reused; the receiver depth and candidate depth are evaluated at a common continuous light-plane coordinate. The shader does not use a shadow-map texel ID to decide whether a candidate exists. NDC warp still affects filter sample positions; the hard-shadow query uses the original receiver position. No SSCS or additional visibility pass is needed.

The grid resolution is increased from 128² to 512². Before FP64 confirmation, the new method rejects definite non-covering triangles with FP32 bounds and signed edge functions, retaining uncertain candidates. It also rejects candidates whose minimum depth is farther than the receiver (with padding). The reference uses the same denser grid but does not apply the new prefilter. Do not compare its current timing with the 128² control as if the two implementations were identical. The projected geometry, extra bins and candidate lists incur storage and rebuild/upload costs. They are not included in the existing visibility-pass timestamp. There is no claim of guaranteed zero errors under all numerical, clipping, geometric or filtering conditions. This is an analytical geometry-assisted visibility query rather than conventional depth-only shadow-map bias.

### Regression tests

The CPU-only Release build and CTest passed. Mesa llvmpipe compiled and linked 30 shader variants, 144 affine tests and 288 synthetic geometry tests passed. The new method recovers the explicitly unsampled blocker in the synthetic tests. The additional offline Ridge fixture uses the actual 32,924-triangle terrain and boxes, CPU camera rays, a ray-sampled 256² shadow map and the real GLSL visibility shader. The independent binary reference traces a ray toward the sun. For each of NDC 0 and 8, 10,126 eligible receiver pixels (8,728 lit, 1,398 shadowed) were tested. The hard-shadow results were:

| Warp | Method | False shadows | Missed shadows |
|---|---|---:|---:|
| 0 | Surface normal (3x3) | 0 | 203 |
| 0 | Surface complete | 0 | 0 |
| 8 | Surface normal (3x3) | 0 | 552 |
| 8 | Surface complete | 0 | 0 |

Across eight matched combinations of warp and filter mode, Surface complete matched Geometry coverage exactly for every eligible receiver. This is equivalence to the geometry control for the filtered modes, not proof of exact physical soft-shadow visibility. The fixture checks 476,882 projected triangle/bin memberships, including edge points. The Ridge grid has 64,366 occupied bins and 551,515 triangle references (8.57 candidates per occupied bin, maximum 117). Results do not represent a full native camera/shadow rasterization test or hardware performance measurement. See `results/verification/v0.3.2` for the recorded output. Reproduce the offline fixture on Linux with software EGL, numpy and a CPU-only Release build:

```sh
cmake -S . -B build-cpu -DGFX_RESEARCH_BUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-cpu
python tests/surface_terrain_gl.py build-cpu/coverage-terrain-fixture
```

On Windows, rebuild the native desktop project and compare the methods at 256², warp 8, hard shadows with split comparison disabled when measuring GPU cost. Use the 16-case smoke profile before the full study.


## v0.3.3: receiver-anchored filtered visibility

The v0.3.2 filtered geometry control extrapolated the receiver plane to displaced taps, even outside the receiver triangle. On nonplanar terrain this compares neighboring real surfaces against a fictitious receiver depth. The resulting mesh-shaped false occlusion occurs in both fixed PCF and PCSS blocker/filter stages. Hard visibility remains unchanged.

Let `p` be the original receiver in unwarped light coordinates and `s` the normalized light-plane displacement per unit depth toward the light. The ray is `q(z) = p.xy + s * (p.z - z)`. Each candidate triangle is sheared into this ray's coordinate system and tested for finite triangle coverage at the origin. Its depth must be closer than the receiver by a numerical margin. The originating primitive is excluded; other triangles, including actual terrain blockers, are not excluded. A 2D grid traversal visits bins intersecting the ray segment, with FP32 bounding-box rejection and FP64 confirmation. Each visibility query can exit at the first blocker.

- Mode 0: unchanged central hard test.
- Mode 1: nine receiver-anchored directions, with the offset defined at the light near plane by the inverse-warped 3x3 sample pattern. It is a fixed-footprint PCF-style geometric alternative, not identical to conventional texel PCF.
- Mode 2: thirteen directions across the solar angular disk (radius 0.266 degrees). This replaces the 25-tap blocker search plus 13-tap PCSS filter for Surface complete only. Penumbra width follows actual blocker separation. This is direct angular visibility, **not classical PCSS**.
- Mode 3: the same thirteen directions, with an angular extent no smaller than the inverse-warped one-texel near-plane footprint. This is a geometric alternative to PCSS with a minimum PCF radius.

These paths use existing projected geometry buffers and the receiver primitive ID. There is no SSCS, no ray marching, no new rendering pass, and no global tunable bias. There are analytical ray/triangle tests and grid traversal; this is not a pure shadow-map depth bias. The other methods, including Geometry coverage (control), retain historical conventional filtering. The GUI indicates when split comparison uses different filter models; the study manifest and report identify the changed modes for Surface complete. Do not mix v0.3.2 and v0.3.3 filtered study results as if they were the same algorithm. The binary hard-reference metrics for filtered shadows remain diagnostic only. The 16-ray soft reference in the native study approximates a uniform angular disk, not the identical thirteen-direction sampling pattern; sampling differences may remain even when geometry queries are correct.

The offline regression now independently traces world-space BVH rays at the same directions for each filtered mode, instead of checking only agreement with the old geometry control. This tests query correctness at matched directions, not superiority of the new filter model. Tests use ray-generated G-buffers and software OpenGL; they are not native GPU benchmarks. The light volume and float projection precision still impose limits. Native GPU timings, temporal behavior, penumbra quality and the full desktop build remain to be verified. The direct angular method removes 25 blocker-search queries, but each angular query may traverse multiple bins, so speedup is not guaranteed.

```sh
cmake -S . -B build-cpu -DGFX_RESEARCH_BUILD_APP=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-cpu
ctest --test-dir build-cpu --output-on-failure
python tests/surface_terrain_gl.py build-cpu/coverage-terrain-fixture 256
python tests/surface_terrain_gl.py build-cpu/coverage-terrain-fixture 512
```

Recorded verification: Release CPU build and CTest passed; 30 GLSL variants compiled and linked on Mesa llvmpipe; 144 affine and 288 geometry execution tests passed. Ridge regression: two map sizes (256, 512), three warp strengths (0, 8, 16), four filter modes; 10,126 matched receivers per combination and zero mismatches against the matched-direction independent BVH reference in all 24 combinations (243,024 receiver-mode evaluations). Hard mode had zero false/missed shadows for all six size/warp combinations. See `results/verification/v0.3.3`. These are repeated configurations of one terrain, not independent samples of all possible scenes.


## v0.3.4

The proposed adaptive variant, exact matched-mask report, and native performance profile are documented in [ADAPTIVE_STUDY.md](ADAPTIVE_STUDY.md). The earlier modes and measurements are historical.
