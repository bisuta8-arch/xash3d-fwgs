# OpenGL 4.6 renderer foundation

This directory is an isolated GLSL 4.60 shader prototype for a future desktop OpenGL
renderer. It is deliberately separate from the existing `gl2_shim` sources.

## Compatibility boundary

- Existing GL2/ES shader generation remains unchanged.
- These shaders require a desktop OpenGL 4.6 context and are not intended for GLES1,
  GLES2, WebGL, or the legacy fixed-function emulation path.
- The engine must select this shader set only after creating and validating a GL 4.6
  core context. Do not select it merely because the GLSL source files are present.

## Current prototype

- Vertex stage: model/view/projection transforms and tangent-frame data.
- Fragment stage: linear-space albedo, tangent-space normal mapping, gloss-to-roughness
  conversion, GGX microfacet specular, Lambert diffuse, ambient occlusion, and exposure.
- Material textures: albedo, normal, gloss, and AO.

## Integration still required

This is a shader foundation, not a wired renderer. Runtime integration must add capability
detection, GL 4.6 context selection, uniform/texture binding, tangent attribute generation,
shader compilation diagnostics, and a fallback to the existing renderer. Parallax,
HDR post-processing, bloom, screen-space reflections, and water remain later stages.

All lighting inputs are expected in linear color space. The fragment shader returns linear
HDR color; a later tone-mapping pass must convert it for display.
