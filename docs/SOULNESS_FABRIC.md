# Soulness Fabric — Studio Model Materials

Soulness Fabric extends the existing studio-model PBR path. It is designed for cloth, uniforms, gloves, sleeves, backpacks and other fabric surfaces without changing the GoldSrc studio-model format.

## Material texture

Place an optional texture next to the model's other material maps:

`materials/<model>/<texture>_fabric.tga`

The texture is RGBA:
- **R — fabric mask:** 0 = no fabric response, 255 = full fabric response.
- **G — weave strength:** controls the visibility of the micro-weave.
- **B — fiber sheen:** controls the directional fiber highlight.
- **A — material profile:** encode profile 0–6 as grayscale values 0, 43, 85, 128, 170, 213 or 255. This lets different model textures use different fabric types in the same scene.

The map is loaded through the existing studio PBR material lookup. It is sampled only when a free texture unit is available; the shader falls back cleanly when the map cannot be bound.

## Fabric profiles

By default, each fabric map selects its own profile through its alpha channel. Set `r_soulness_fabric_type` to override the profile globally:

| Value | Profile | Visual response |
|---:|---|---|
| 0 | Cotton | matte, fine diffuse weave |
| 1 | Wool | very rough, soft and fuzzy response |
| 2 | Silk | smoother surface and stronger directional sheen |
| 3 | Denim | coarse, dry weave with low sheen |
| 4 | Leather | tighter grain and restrained sheen |
| 5 | Synthetic | smoother, brighter fiber response |
| 6 | Knit | pronounced soft weave and back-scattering |

## Controls

- `r_soulness_fabric 1` — enable fabric shading.
- `r_soulness_fabric_type -1` — use per-texture profiles from `_fabric.tga` (default).
- `r_soulness_fabric_type 0..6` — override all fabric maps with one profile.
- `r_soulness_fabric_intensity 0..2` — overall fabric response.
- `r_soulness_fabric_detail 0..2` — micro-weave contrast.
- `r_soulness_fabric_sheen 0..2` — anisotropic fiber highlight.
- `r_soulness_fabric_sss 0..2` — soft back-scattering.
- `r_soulness_fabric_wind 0..2` — animated wind-driven fold shading.
- `r_soulness_fabric_wind_speed 0..4` — speed of the wind pattern.
- `r_soulness_fabric_motion 0..2` — additional animated fold intensity.
- `r_soulness_fabric_water 0..1` — wetness response: darkening, lower roughness and stronger sheen; wetness also reduces vertex movement.
- `r_soulness_fabric_deform 0|1` — enable/disable GPU vertex deformation for fabric-material studio meshes.
- `r_soulness_fabric_amplitude 0..2` — maximum vertex displacement in model units.

## Rendering details

The shader derives a tangent frame from screen-space position and UV derivatives, so it does not require changing the MDL vertex format. It uses that tangent for an anisotropic highlight, adds subtle UV-frequency weave modulation, adjusts roughness by profile, and adds a restrained back-light response. Animated wind and motion controls add time-varying fold/crease shading in the fabric tangent frame. In addition, when vertex texture sampling is supported, the studio vertex shader samples the `_fabric` map red channel and applies procedural displacement only where that mask is nonzero; this changes the mesh silhouette rather than only its lighting. The same red channel controls the strength of the fragment-level fabric response. If vertex texture sampling is unavailable, the fabric surface shading remains active but vertex deformation is disabled. Wetness darkens the fabric, lowers roughness, adds a soft wet sheen and reduces the deformation amplitude.

This remains a procedural visual approximation, not a physical cloth solver or haptic feedback. Vertex displacement is generated on the GPU from UVs and time; it is not constrained by cloth topology, does not collide with the body or world, and does not calculate tension, gravity or water mass. It is enabled for meshes using a `_fabric` material map; within those meshes, the map's red channel masks both vertex displacement and fragment-level fabric shading. The existing CPU skinning stage still poses the base vertices using the model's bone weights before this GPU displacement is applied, so the animated mesh remains attached to its skeletal pose. This is not yet per-bone cloth simulation. Wind and wetness are currently renderer controls, not automatically sampled from world weather or water volumes. A future physical solver would need explicit cloth regions/weights and collision constraints.

## Compatibility

- GLSL 1.20-compatible shader syntax, using the same derivative-based tangent construction already present in the studio PBR shader.
- Existing studio PBR maps and material naming remain unchanged.
- The fabric map uses an additional texture unit when one is free. On hardware without a spare unit, the material map is ignored rather than stealing a unit used by normal, ORM, environment, emissive or SSR textures.
