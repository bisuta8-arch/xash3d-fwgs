# Xash3D FWGS — Build 5090 development plan

This branch is the integration branch for the user's Build 5090 work.
It is based on `fix/studio-gloss-specular` so the existing studio gloss,
Fresnel, bump-relief, Lambert, entity-light and environment-light changes
remain the baseline.

## Compatibility requirements

- Preserve GoldSrc game/mod compatibility and existing asset lookup behavior.
- Keep all new rendering features opt-in or provide safe defaults.
- Missing material maps must fall back to the existing renderer without errors.
- Keep Android, Windows and Linux build paths supported.
- Do not claim a feature is available until its implementation and build/runtime
  checks are complete.

## Planned implementation stages

1. **Stabilize studio materials**
   - Verify `gl_specular 0/1` and
     `materials/<models>/<texture>_gloss.tga` lookup and fallback.
   - Verify `gl_bump_scale` and the studio lighting cvars.
   - Add/extend focused validation before adding more shader paths.

2. **Material pipeline**
   - Add optional roughness and metallic maps with documented naming and
     channel conventions.
   - Keep gloss-map-only content working unchanged.
   - Ensure missing maps preserve legacy rendering.

3. **Renderer abstraction and Vulkan capability detection**
   - Introduce Vulkan only behind build/runtime capability checks.
   - Select hardware ray tracing only when the device exposes the required
     Vulkan extensions and features.
   - Provide Vulkan rasterization as the fallback; retain existing OpenGL/GLES
     renderer paths on unsupported devices.

4. **Hybrid ray-tracing effects**
   - Implement effects incrementally, beginning with one validated effect.
   - Keep screen-space/raster fallback paths where hardware RT is unavailable.
   - Avoid making ray tracing a requirement for launching legacy games.

5. **Platform validation and release**
   - Build and test Android, Windows x64 and Linux x64 independently.
   - Record compiler/toolchain versions and test results.
   - Publish Build 5090 only after the version metadata, binaries and checks
     agree. A build number must not be fabricated by changing a display string.

## Current status

- Integration branch created from `fix/studio-gloss-specular`.
- Existing studio-rendering changes are the baseline, not newly reimplemented
  in this branch.
- Vulkan/ray-tracing implementation and cross-platform build validation remain
  pending.
