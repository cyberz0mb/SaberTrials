# Retired Solar shadow preview

This archived experiment used Sun JK's blocker search and contact-hardening shadow filter for directional light. Saber Trials supplied the BSP surfaces, material stages, static and moving shadow maps, animated Ghoul2 poses and menus. The shipping Windows renderer choices are Vulkan, Rend2 and Vanilla. [Current Vulkan renderer](../../docs/Vulkan-Renderer.md)

## Source and credits

Sol (Sol-Vulpes) and the Sun JK contributors developed Solar lighting. Sun JK is derived from JKR by Bishop-R and the JKR contributors. The source for this port is `crates/sjk-viewer/src/sun_visibility.wgsl` from **98822803cd7aba5ac2f5caebed3770d885e7e24d**, release 2026.1204.1. The upstream file's SHA-256 is `4e3d4a654f25f27ea31014949bdc51e1c54baa2cc4735bb8334d2b28c90dcd66`. [Sun JK solar shadow source](https://github.com/Sol-Vulpes/SJK/blob/98822803cd7aba5ac2f5caebed3770d885e7e24d/crates/sjk-viewer/src/sun_visibility.wgsl) · [Sun JK credits](https://github.com/Sol-Vulpes/SJK/blob/98822803cd7aba5ac2f5caebed3770d885e7e24d/CREDITS.md)

On December 5, 2026, Saber Trials translated the bilinear blocker search, golden-angle Gaussian reconstruction, world-space penumbra and separate moving-caster visibility from WGSL to GLSL. The adaptation decodes the native packed depth images, accounts for their depth convention and precision, and maps the existing softness setting to a bounded sampling budget. The visibility pass retains Saber Trials' material and fixture-emission composition. The original copyright notice and GPL version 2 accompany the source in `NOTICE` and `LICENSE`.

## Build

From this directory, use glslang with the same optimization setting for both SPIR-V files.

```text
glslang -V -Os -S frag -o st_sun_receiver.spv st_sun_receiver.frag
glslang -V -Os -S frag -DST_FIXTURE_EMISSION -o st_sun_emission.spv st_sun_receiver.frag
```

The two binaries replace the native sunlight and emissive-sunlight fragment modules in the optional renderer target. The descriptor sets, push constants and vertex inputs follow Saber Trials' existing Vulkan sunlight pass. Static blockers influence the width of the penumbra. Moving actors have their own contact filter and keep their animated silhouettes.
