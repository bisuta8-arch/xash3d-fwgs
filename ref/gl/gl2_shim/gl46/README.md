# OpenGL 4.6 renderer foundation

This directory is an isolated GLSL 4.60 prototype for a future desktop OpenGL renderer.
It is deliberately separate from the existing `gl2_shim` sources.

## Compatibility boundary

- Existing GL2/ES shader generation and the GLES1 NanoGL path remain unchanged.
- These shaders require a desktop OpenGL 4.6 core context. They are not for GLES1,
  GLES2, WebGL, or the legacy fixed-function emulation path.
- The engine must select this shader set only after creating and validating a GL 4.6
  core context. The current renderer does not yet select or execute these files.

## Shader stages in this prototype

- `surface.vert/.frag`: model transforms, tangent frame, normal mapping, parallax
  occlusion mapping, gloss-to-roughness, GGX microfacet specular, Lambert diffuse,
  ambient occlusion, and linear HDR output.
- `water.vert/.frag`: animated dual-flow normal maps, scene-color refraction,
  depth-based absorption, and environment-cubemap Fresnel reflection.
- `fullscreen.vert`: fullscreen post-processing pass.
- `bloom_extract.frag`: HDR threshold and soft-knee bloom extraction.
- `bloom_blur.frag`: separable Gaussian blur (run once per axis).
- `tonemap.frag`: ACES-fitted tone mapping and bloom composition.

## Required runtime integration

This is shader source, not a wired renderer. Runtime work is still required:

1. Detect/create a desktop GL 4.6 core context without changing Android/GLES context
   creation or the current GL2/GLES fallback.
2. Add a dedicated GL46 program manager with compile/link logs and safe resource cleanup.
3. Supply model tangent attributes and bind material textures/uniforms.
4. Create HDR scene color/depth targets, water refraction inputs, environment cubemaps,
   and ping-pong bloom targets.
5. Add render-graph ordering and state restoration around opaque, water, post-process,
   and HUD passes.
6. Validate on real GL 4.6 hardware and keep a tested fallback for unsupported systems.

No existing renderer source, build target, or GLES shader was replaced by this prototype.
The shader files are not yet compiled or runtime-tested. Parallax, water, bloom, and tone
mapping require the texture inputs and render targets described above.

Lighting inputs are expected in linear color space. The surface shader outputs linear HDR;
tone mapping converts it to display color. Configure framebuffer sRGB and `uGamma`
consistently to avoid double gamma conversion.
