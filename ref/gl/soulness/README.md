# Soulness Renderer

A clean, isolated renderer foundation for Xash3D FWGS.

## Design rules

- GLSL 1.40 is the shader baseline (`#version 140`).
- Existing renderer code remains unchanged during initial development.
- New code lives under `ref/gl/soulness/` until the integration points are reviewed.
- No experimental shader implementations are copied from older Soulness branches.

## Initial milestones

1. Verify that the active OpenGL context supports GLSL 1.40.
2. Add a small shader-program lifecycle with compile/link diagnostics.
3. Add a minimal fullscreen-independent base material pass.
4. Integrate incrementally after the standalone foundation builds.

## Compatibility

GLSL 1.40 requires an OpenGL 3.1-class context or an implementation exposing the required shader language version. The renderer must check the actual context and fail closed: if GLSL 1.40 is unavailable, leave the existing renderer in control.
