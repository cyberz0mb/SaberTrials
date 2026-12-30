# Rounded black crystal blade

The original black path used an oversized `RT_LINE` camera-facing rectangle
and a texture with a permanently baked white border. It ignored White Core,
produced a broad flat center, and stretched the tip along the blade.

Black crystals now use an original closed MD3 mesh with a circular cross-section
and rounded tip. It is 114 vertices / 224 triangles, scaled from the existing
blade radius and exact animated blade length. One native model entity draws the
body, preserving scene depth/occlusion and camera render flags. The opaque body
does not use forced post-processing or cast an extra stencil shadow.

The black core keeps a radius of 16% of the configured blade radius.
The optional rim uses up to seven translucent back-facing shells. Depth
testing keeps them behind the solid center at oblique angles. Black uses
neither the stack of camera-facing glow sprites nor a white dynamic light.

In **Saber workbench -> Crystal**, choose **Rim glow** for black or **Blade
glow** for a color. Both use the same saved personal brightness setting,
`st_bladeGlow`, from 0 to 100 with a default of 70. At 0 only the core
remains. At 100 colored blades use the original full glow. White core
remains independent for colored blades. Applying saves the draft for both
hilts. Changing brightness leaves scene lighting and other players alone.

**Saber trails -> Appearance -> Style** includes Water, Flame, Electrical
and Lightning. These styles also animate the blade while it is held still.
The blade effect uses the crystal's brightness slider. The swing trail
keeps its own glow, opacity, density, speed and quality settings. Use
**Match saber color** or select a separate primary color. For Water use
**Water color** and select **Saber color** or **Custom**. Electrical has
tighter arcs than Lightning. These are client-side effects and use the
existing radial glow texture. Only the local player's blade gets them.

`black_blade.py` generates the model using the MD3 structures in OpenJK's
`codemp/qcommon/qfiles.h`. Clockwise triangle winding matches stock JKA MD3s;
generation checks offsets, index bounds and nondegenerate quantized faces.
It uses no stock model geometry or textures.

For the current build use the engine, ui, trials, base and ja roles in
`docs/SaberTrials-Windows-source.zip`. The older standalone black-blade
builder uses an earlier frontend. The existing crystal PK3 provides the
mesh and shaders used here.

The scene-submission test in `tests/black-sabers/render_contract.cpp`
checks the slider range, camera flags, size, tip position and fallback. It
also compares 42 colored-blade cases and checks personal trail ownership.
The native actor effect tests exercise animation, geometry budgets and
zero brightness. Appearance and multiplayer acceptance are separate in-game checks.
