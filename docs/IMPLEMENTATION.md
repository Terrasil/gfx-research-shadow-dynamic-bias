# Implementation details

Dynamic (`dynamic`) runs after the receiver G-buffer and light map are available. The lighting pass reads its output mask. The same fullscreen fragment program runs for all receivers, including pixels on the same triangle. A change to light-space NDC warp changes the inverse-mapped tap positions and the propagated numerical allowance.

### Visibility calculation

For each in-bounds tap use its inverse-warped center $p_t$ and the receiver coordinate $p_r$. The offset $d=p_t-p_r$ lies in unwarped light NDC. The receiver depth change is $R=g_r\cdot d$. Reset $R$ to zero if extrapolation leaves the open depth interval. The signed caster change $C=g_{c,t}\cdot d$ comes from `depthSlope.yz` at the sampled texel. The light pass stores zero for singular slopes.

```math
A_t=s B_N+T_t+\max(0,R-C),\qquad \chi_t=\mathbf{1}[z_r+R-z_t>A_t].
```

$T_t$ already includes the common scale. This is equivalent in exact arithmetic to requiring $z_r-z_t+\min(R,C)>sB_N+T_t$. On a common plane the geometric correction vanishes. Use `Bias magnitude` to see the positive allowance at the center sample. Empty or out-of-range taps contribute no occlusion.

The optional `-sscs` control uses camera-visible positions in 16 steps along 25 cm toward the sun. It adds a hit for an in-bounds sample between 1 cm and 10 cm behind a visible surface. In split mode scissoring limits this control to the left side. Timing excludes that pass. No SSCS mask or evaluation ray is read by Dynamic.

### Historical controls

The `full` and `selective` controls use a packed caster normal at the center texel and a footprint allowance. Their measurements from earlier versions are separate from the per-tap endpoint comparison. The following table describes the ray-sampled experiment.

| Component | Controlled experiment |
|---|---|
| Light projection | Orthographic directional light, half-width 128 m, depth range 512 m, centered separable warp |
| Geometry | Triangles from the exact input PGM samples and embedded box geometry |
| Stored depth | First geometric hit along the inverse-warped texel-center ray, rounded to D24 and represented as float |
| Receiver depth | Direct light-space position from a camera ray, rounded to float32 with a depth-space conversion allowance |
| Receiver plane | Quantized octahedral SNORM16 face normal with a propagated gradient error |
| Caster plane | Signed tap gradients for Dynamic, plus the center plane for Full and Selective |
| Visibility | One hard-shadow tap or nine equally weighted PCF taps |
| Reference | Double-precision first positive ray hit toward the sun, skipping the receiver triangle and distances of 1 µm or less |
| Evaluation | Visible receivers with a light-facing cosine of at least 0.05, depth in (0,1), and max absolute unwarped NDC below 0.995 |

The slope baseline applies the stored caster slope in warped texel-depth units and models the constant-plus-slope policy in the comparison stage. Direct texel-center rays isolate the bias comparison from rasterization under the warp. Hardware raster bias and PCSS remain possible comparison cases. The archived profiles use fixed camera views.

## OpenGL application

The perspective camera rasterizes the terrain into receiver textures each frame. The light pass rasterizes a bounding rectangle for each warped triangle. It inverse-maps the center of each texel in that rectangle, tests coverage against the unwarped triangle, and interpolates depth. This keeps curved edges of warped triangles from being approximated by straight chords. Camera motion reuses the light map. A change to the terrain, light direction, map size or warp strength rebuilds it.

The live app, analytical OpenGL viewer and optional WebGL viewer use the same comparison shader in `shaders/shadow.frag`. The analytical viewers consume the ray-sampled map and receiver data. The live app supplies its rasterized camera and light targets. Both desktop views expose `R32UI` for the packed-plane controls. Dynamic uses the signed gradient components already present in the slope control. The live display stores the shadow mask and diagnostic bias channel in an `RG8` texture.

The timing mode warms each arm with 40 draws, measures batches of 20 draws, and alternates order over 24 pairs. Draw queries cover the visibility shader. Display, framebuffer readback, and scene and map preparation occur outside the measured batches.

At matched parameters the extra gradient term can only turn a shadow into light or preserve the classification. The analysis verifies the resulting inequalities for false-shadow and missed-shadow counts per configuration and region.

## Reproduction

The [experiment commands](../README.md#experiments) generate the 192-case matrix and six paired architectural views. The `post` profile uses first-hit distance along a ray toward the light. The box-foot metric from the earlier suites is separate. Use `tests/post_report.py` for `post` and `tools/analyze_raster.py` for timed profiles.

The five-project archive includes `Research/paper_images.py`. For the architectural illustrations, pass the ordinary gallery as the input and the contact gallery with `--contact`. `tests/contact_report.py` supplies the registered first-page crops and paired counts. Captions and arrows stay in the LaTeX source.

For the geometric profiles, use `tools/analyze.py` with the pilot directory, optional `--production` directory and a fresh `--out` directory. The optional HTML viewer must be regenerated from fixtures produced by the same version of the executable. It expects independent hard-shadow masks for all eight methods and the reference.
