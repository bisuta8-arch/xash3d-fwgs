# Hybrid Vulkan renderer roadmap

## Goal

Add an optional Vulkan renderer for Windows, Linux and Android without removing
the existing OpenGL, GLES or software renderers. The renderer must select the
best supported path at runtime and must never require ray-tracing extensions
to start the game.

## Runtime paths

1. **Vulkan ray tracing (desktop, optional):** enable only when the physical
   device exposes the required acceleration-structure, ray-tracing-pipeline
   and buffer-device-address features and the engine can create all required
   resources. Use this path for ray-traced reflections, shadows and indirect
   diffuse lighting.
2. **Vulkan rasterization (desktop and Android):** the Vulkan fallback when
   the loader/device supports the required baseline graphics features but
   ray tracing is unavailable. Use raster PBR lighting, shadow maps, screen
   space reflections and screen-space ambient occlusion as available.
3. **Existing OpenGL/GLES/software renderers:** retain as the compatibility
   fallback for devices without a usable Vulkan implementation and for
   legacy mods.

Ray tracing is a capability, not a platform assumption. Android devices must
not be assumed to expose ray-tracing extensions. Query the physical device
and enable optional features only after checking extension and feature support.

## Integration boundaries

- Implement Vulkan as a separate RefAPI renderer library; do not add Vulkan
  calls to the engine's platform-independent game or client code.
- Keep the current `ref_gl`, GLES and software targets buildable and selectable.
- Share asset loading and material naming conventions where practical, but
  keep API-specific GPU resources inside the renderer.
- Keep the renderer's baseline build independent of optional ray-tracing
  extensions so Android and non-RT desktop builds remain possible.
- Use the existing RefAPI lifecycle and renderer-selection mechanisms. Do not
  change the default renderer until the new backend passes compatibility tests.

## Material conventions

The Vulkan renderer should preserve GoldSrc diffuse textures and support
optional sidecar maps, loaded relative to the material path:

- `<texture>_normal.tga`: tangent-space normal map.
- `<texture>_gloss.tga`: legacy gloss/specular mask; white means stronger
  specular response and black means weaker response.
- `<texture>_roughness.tga`: roughness, with a documented channel convention.
- `<texture>_metallic.tga`: metallic mask.
- `<texture>_ao.tga`: ambient-occlusion mask.

Missing maps must have safe defaults. Existing GoldSrc assets must render
without requiring material conversion. The current studio gloss/specular work
in this branch should be treated as a compatibility input, not discarded.

## Implementation sequence

### Phase 1 — renderer and capability foundation

- Add a `ref_vk` library implementing the existing RefAPI contract.
- Add Vulkan instance/device creation, swapchain lifecycle, resize handling,
  device-loss handling and validation-layer support in development builds.
- Enumerate devices and record support for baseline Vulkan and optional RT
  features.
- Add a deterministic runtime selector: RT -> Vulkan raster -> existing GL/GLES.

### Phase 2 — raster parity

- Implement depth, opaque geometry, studio models, world/brush surfaces,
  textures, lightmaps, transparency, sprites, particles, decals and UI.
- Match existing renderer behavior before introducing new lighting defaults.
- Add PBR material sidecar loading while preserving legacy texture behavior.

### Phase 3 — ray tracing

- Build bottom-level acceleration structures for static and dynamic geometry.
- Build/update top-level acceleration structures as entities move.
- Add ray-traced shadows, reflections and diffuse global illumination as
  independently switchable features.
- Provide denoising and temporal accumulation with reset rules for camera,
  scene and resolution changes.

### Phase 4 — Android and fallback quality

- Build and test Vulkan raster on Android devices with Vulkan support.
- Enable RT only on Android devices that explicitly expose the required
  extensions and features; otherwise remain on Vulkan raster or GLES.
- Add quality presets and dynamic resolution without changing game logic.

## Required validation

- Build Windows x64, Linux x86_64 and Android arm64.
- Test a device with RT support and devices without RT support.
- Test renderer startup, resize, alt-tab/backgrounding, device loss and
  shutdown/restart.
- Compare representative Half-Life maps and studio models against `ref_gl`.
- Verify that missing sidecar maps and old mods never prevent rendering.

## Current status

This document defines the integration contract and staged plan. It does not
claim that a Vulkan renderer or hardware ray tracing is implemented yet.
Each phase must land as a separately buildable change with tests before the
next phase is enabled.
