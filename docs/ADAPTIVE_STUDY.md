# Adaptive Dynamic Bias (proposed), v0.3.4

## Research objective

Retain the complete geometry-assisted visibility of Surface Complete while reducing the GPU cost of its candidate tests. No SSCS, temporal accumulation, or user-selected bias. This is a geometry-assisted visibility algorithm, not a pure scalar depth bias. The geometry-assisted anchored 3x3 and angular-disk modes are not conventional PCF/PCSS implementations. Historical depth-map PCF/PCSS methods remain available. No claim of novelty or universal exactness is made at this stage.

## Algorithm

1. Reconstruct the receiver at the actual G-buffer position, using the original triangle plane and the existing numerical tolerance.
2. Test the primitive identified by the central shadow-map texel against the actual ray. A confirmed hit terminates the visibility query; an empty texel or rejected candidate does not establish visibility.
3. For each cell, conservatively remove projected triangles that cannot overlap its padded rectangle. For a triangle edge with oriented edge function `E(x,y)` and cell center `c`, half-width `h`, reject only if `E(c) + h*(|d.x|+|d.y|) + margin < 0`. Keep degenerate projections. Depth-order remaining candidates by minimum vertex depth. The original AABB CSR is retained as a comparison control and for rays crossing the light-volume boundary.
4. Reject a cell if its minimum triangle depth is behind the receiver. In depth-ordered cells, stop at the first candidate whose minimum depth is behind the receiver. Bounds deliberately include margins. A ray traverses all required cells unless a blocker is confirmed.
5. Transform the projected triangle into coordinates sheared by the actual ray direction. Use FP32 edge determinants with propagated rounding-error estimates. If the signs are unambiguous and strictly interior, compare depth using unnormalized barycentric weights. When all vertex depths agree with the comparison, avoid the weighted-depth calculation. If a sign or depth is ambiguous, evaluate the original FP64 predicate. This is an engineering error enclosure, not a formally certified interval arithmetic implementation for all hardware.
6. Accumulate binary visibility over exactly the same sample directions as Surface Complete.

## Measurement protocol

Run in Release on the same GPU, without split view, SSCS, or concurrent applications. Use the same light, scene, resolution, and filter for each pair. The performance profile uses Ridge at 1600x900, shadow maps 256 and 512, NDC warp 0 and 8, four filters, and 20 GPU timestamps per arm/case. It measures the visibility pass, not complete application frame time. Geometry build and CPU-side buffer upload submission times are recorded separately; CPU upload submission time does not measure asynchronous GPU transfer completion.

```powershell
.\Run_Surface_Study.ps1 -Profile smoke -Exe .\cmake-build-release\gfx-research-shadow-dynamic-bias.exe
.\Run_Surface_Study.ps1 -Profile performance -Exe .\cmake-build-release\gfx-research-shadow-dynamic-bias.exe
```

The 15-arm study also includes historical constant (two settings), slope, receiver-plane, numerics, footprint, full, dynamic and surface variants. There is no SSCS in these profiles. Compare `surface-complete` with `adaptive` for the SAME filter model. Compare hard mode across all arms; soft comparisons with historical PCF/PCSS need explicit disclosure that the sample models differ.

- `adaptive_agreement.csv`: actual per-pixel difference of the two rendered 8-bit visibility masks on eligible reference pixels.
- `adaptive_paired.csv`: paired median GPU timestamps, speedup and mask agreement.
- `coverage_cost.csv`: original and additional compact CPU build times, CPU upload submission time, SSBO payload bytes and reference counts per projected-grid revision. The experiment retains both CSR variants; no claim that extra memory or preprocessing is free.
- `raster_quality.csv`, `soft_quality.csv`, `raster_timing.csv`: independent reference metrics and raw timing samples.

## Offline regression

Tests executed on Mesa llvmpipe software OpenGL, not on the user's GPU. See `results/verification/v0.3.4`. At 256 and 512, NDC 0, 8, 16, and four modes, 243,024 eligible pixel comparisons agreed with Surface Complete on the Ridge fixture. The fixture uses a CPU-generated ray G-buffer and shadow map; it is not the native desktop rasterization path. The original projected grid contains 551,515 references and the compact grid 342,093 (37.97% fewer). All 476,882 sampled triangle/bin membership points were retained at each fixture setting. Original geometry and rendering remain unchanged. The software timing pilot is a wall-clock measurement including software-driver overhead and is not a hardware GPU result.

## Limitations

Additional geometry storage and preprocessing may outweigh the pass savings on frequently changing meshes or lights. The experimental implementation builds both the original and compact grids for comparisons. Grid data are reused across changes to camera, resolution and NDC warp; changing the mesh or light direction rebuilds it. The grid has fixed size 512x512 in unwarped light space, independent of the shadow-map resolution. Projection, near-plane clipping, floating-point errors, sample-model differences, and rasterization can affect native accuracy. CPU and GLSL regression do not replace native validation, and no new publication results should be asserted until actual measurements are available.
