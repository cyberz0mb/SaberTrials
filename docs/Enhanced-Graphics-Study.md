# Saber Trials graphics study

Sun JK builds its renderer in Rust on wgpu, which can use Vulkan, DirectX 12 and other graphics backends. Saber Trials implements the visual changes in its existing Vulkan and Rend2 renderers so maps, player models, effects and menus continue to use Jedi Academy’s material system. [Sun JK renderer dependencies](https://github.com/Sol-Vulpes/SJK/blob/587af9922d1bbd1db07fff631728477978961b82/crates/sjk-viewer/Cargo.toml)

## December 4 lamp and shadow reference

The Tatooine screenshots show three distinct effects. The blue strip casts violet light across the plaster, the recessed white lamp brightens the side of a character facing it, and the overhead bars cast a pattern on the floor. The reference uses baked bounce, per-pixel model lighting, lamp shadows, 100% fixture intensity and 400% lamp reach. Sol and the Sun JK contributors use emissive map surfaces as light sources and evaluate their influence on nearby materials. [Sun JK fixture lighting](https://github.com/Sol-Vulpes/SJK/blob/7f4ed4c36de4a56fe2cdb80901023243546d956b/crates/sjk-viewer/src/lamp_lights.rs) · [Sun JK point lighting](https://github.com/Sol-Vulpes/SJK/blob/7f4ed4c36de4a56fe2cdb80901023243546d956b/crates/sjk-viewer/src/point_lights.wgsl)

Saber Trials reads the bright portions of a fixture's material when a map loads. Long strips contribute light along their length. The renderer uses the fixture color, the distance and angle to the receiving surface, the surface texture, and the geometry between them. Per-pixel model lighting lets the side of a character nearest a lamp brighten as they approach. Stationary fixtures also work with **Sun position** set to **Map**.

In **Setup → Graphics → Lighting → Light sources**, **Lamp reach** sets how far the light travels. **Lamp light intensity** changes its brightness and **Bounced light** uses the map's baked indirect lighting with a local fill around lamps. In **Shadows**, lamp shadows control local occlusion. World and character sun shadows control directional silhouettes. Sun shadow edges and distance affect the local sun in Fixed and Cycle modes. Auto chooses renderer-specific values. Manual starts from the last Auto settings.

Matched captures on stock Tatooine showed blue spill on the plaster above the strip and on Hollow Ichigo beside it. At the white wall lamp, his near shoulder and horns caught the light. A second lamp projected his silhouette onto the wall. At noon, both renderers cast the overhead lattice onto the floor. Switching each effect off and on from the same camera made those contributions measurable independently of the baked light and the player's animation.

## December 3 reference clip

The 85-second recording is SDR. Three moments on Tatooine illustrate how Sun JK uses light to describe shape.

| Time | Visible detail | Saber Trials comparison |
| --- | --- | --- |
| 00:23–00:35 | A roof grate breaks up the light on the floor. The violet upper ledge, red door trim and white lamps remain distinct. | Check the authored lightmaps with the saber off. Then compare sunlight beneath a closed panel, a perforated grate and an open frame. |
| 00:40–00:54 | The vehicle and building cast directional shadows across the sand. Grain remains visible in the shaded sand. | Compare the base and far end of a cast shadow from the same camera. Check that an actor’s feet meet the ground and that the surface texture survives the shadow. |
| 01:11–01:13 | A red blade lights the plaster beside the player. The distant archway keeps its own color. | Compare a red and a cyan blade at the same wall and check an unlit part of the room in both frames. |

Sun JK estimates the separation between the object blocking the sun and the surface receiving its shadow. That separation sets the softness of an architectural shadow. It also evaluates moving casters separately. Its saber lights follow the blade and fall off with distance and the angle of the receiving surface. Saber Trials implements these ideas in the native Vulkan and Rend2 paths. [Sun visibility](https://github.com/Sol-Vulpes/SJK/blob/587af9922d1bbd1db07fff631728477978961b82/crates/sjk-viewer/src/sun_visibility.wgsl) · [Blade lights](https://github.com/Sol-Vulpes/SJK/blob/587af9922d1bbd1db07fff631728477978961b82/crates/sjk-viewer/src/saber_lights.rs) · [Surface lighting](https://github.com/Sol-Vulpes/SJK/blob/587af9922d1bbd1db07fff631728477978961b82/crates/sjk-viewer/src/point_lights.wgsl)

At 00:18 the clip shows a white join notice. Sun JK’s source gives a better reference for the chat itself. Its optional game font uses OCR-A with Jedi Academy’s original character widths and stores antialiased glyph coverage. Saber Trials uses its own Unicode text renderer and chat colors. Sol (Sol-Vulpes) directs Sun JK and maintains its contributor credits. [Sun JK fonts](https://github.com/Sol-Vulpes/SJK/blob/587af9922d1bbd1db07fff631728477978961b82/crates/sjk-viewer/src/text/retail_font.rs) · [Contributor credits](https://github.com/Sol-Vulpes/SJK/blob/587af9922d1bbd1db07fff631728477978961b82/CREDITS.md)

In the earlier saber-light test, the area of plaster lit by the red blade grew about fourfold on Vulkan and threefold on Rend2. The distant courtyard kept its color. At midnight the white cantina lamp kept its glow while the adjacent plaster stayed dark. That comparison used the earlier build, which drew the emitting layer over the metal housing and used the map's baked pools of colored light.

Modern chat was checked with server messages and an unsent draft against sunlit stone and in a dark room at 720p, 1080p and 1440p. The same Classic JKA chat sample matched the previous build pixel for pixel at 1080p. These comparisons used SDR output.

## Earlier weather and character-motion footage

| Recording time | Observation | Saber Trials design target |
| --- | --- | --- |
| 00:41 and 02:37–03:54 | A weather selector appears. The outdoor courtyard changes from grey haze to clearer sky with visible flakes. | Let each player choose precipitation. Keep the map's authored weather as the starting choice and check cover at doorways. |
| 13:35 and 14:10 | World and character sun shadows have separate controls. Weather density and quality are independent. Volumetric clouds and storm lightning are off in the weather menu shown. | Tune shadow detail and particle count separately. A player should be able to turn down the cost and keep the effect. |
| 15:27 | The lighting panel exposes bounced light, lamp shadows, sunlight brightness and ambient fill. | Keep interiors readable while preserving the contrast between a lit room and a shaded corridor. Relighting older maps needs a separate comparison against their baked lighting. |
| 18:39–19:18 | Creyon's tail trails the body during movement. At 19:17 the raised blue blade lights his face, chest and hands. A quarter-second later the blade is low and his face returns to shade. | Anchor the colored light to the swinging blade. Compare both poses from the same camera position and use a separate motion test for the tail. |

Sun JK creates its saber-light requests from the transformed blades. Its weather code checks overhead cover and the ground beneath the precipitation. Both are useful references for keeping the effects connected to what is happening in the scene. [Saber lighting](https://github.com/Sol-Vulpes/SJK/blob/603a327dd0c7ecd3f354e96ff822e384923ab7ca/crates/sjk-viewer/src/saber_lights.rs) · [Weather cover](https://github.com/Sol-Vulpes/SJK/blob/603a327dd0c7ecd3f354e96ff822e384923ab7ca/crates/sjk-viewer/src/weather_cover.rs)

## Windows graphics preview

Open **Setup → Graphics → Display** in the preview. **Auto** selects the recommended Performance, Balanced or Quality preset for the active graphics adapter, dedicated memory, resolution, system memory and CPU thread count. You can also choose a preset yourself. Select **Apply changes** to use it. An unknown adapter with otherwise adequate capabilities gets a Balanced recommendation.

The recommendation tests supplied desktop RTX 5080, RTX 5090 and unnamed future-adapter profiles with sufficient reported memory. All three selected Quality at 1440p and 4K on Vulkan and Rend2. When a capable Vulkan adapter omits its memory size, a 2048-pixel texture upload limit alone now yields Balanced. These checks exercise the settings logic. Actual frame times depend on the machine and the scene. **Graphics → Performance → Effects preset** lets players choose Ultra, Cinematic or Custom independently.

| Rend2 setting | Performance | Balanced | Quality |
| --- | --- | --- | --- |
| Dynamic lights, HDR, tone mapping and directional lightmaps | Off | On | On |
| Sun shadows on supported maps | Off | 1024 px | 2048 px |
| Density of personally selected precipitation | 40% | 70% | 100% |

**Outdoor weather** offers Map default, Off, Light rain, Rain and Snow on Vulkan and Rend2. Personal precipitation checks the sky, the ground and moving cover. Rain splashes on solid surfaces and ripples on water. Snow rests on the surface for 3–5 seconds and then fades as it melts. Contact with an exposed, ignited saber produces a small steam puff and a positional sizzle.

**Fog density** independently controls the depth of the mist from 0 to 100. Nearby characters stay easier to distinguish as distant silhouettes lose contrast. Emissive surfaces, dynamic lights and the colors of visible saber blades contribute local halos. These effects run on the player's machine.

Local fixture lighting uses the map's baked indirect fill. Tatooine thunderstorms briefly illuminate the outdoor scene. Fully dynamic indirect lighting and volumetric clouds remain open work. The beta 1.21 development build also supports HDR display output on Vulkan. [HDR display settings](Vulkan-Renderer.md#hdr-displays)

## Tail and cloth motion

The installed `creyon/default` rig contains eight linked tail bones. Its cloth variant defines five cape chains and eight skirt chains with separate stiffness and damping. Sun JK pulls the joints toward the animated pose, preserves bone length and pushes them outside simplified body shapes. The tail can wag at rest. The cape and skirt have their wag disabled. [Sun JK rig dynamics](https://github.com/Sol-Vulpes/SJK/blob/603a327dd0c7ecd3f354e96ff822e384923ab7ca/crates/sjk-viewer/src/rig_dynamics.rs)

Saber Trials applies motion to the visual bones on Vulkan and Rend2. Alien MKX demonstrates a 20-joint tail that tucks during acrobatics and folds against walls. Ichigo Blood Chains demonstrates nine cloth chains across the coat, upper jacket and sleeves. Each model lists its joints in `st_motion.cfg`. Saber attachment points and hit detection use the original animation. [Character motion and authoring](Character-Motion.md)

Check the tail while standing, turning sharply, landing and teleporting. It should follow the animated base, settle after a stop, and restart cleanly after a teleport. Then test one cape against the torso and thighs during a crouch and a saber swing. For crowded matches, spend the most simulation time on nearby characters and use the authored animation at long range.

## What to compare in game

### The stock Tatooine benchmark

In the December 4 Saber Trials recording, the camera visits the indoor lights around 1:33 and the ship courtyard around 4:06. The trail preview shows a flat white wedge around 7:01, and the same shape appears during a swing around 7:44. The accompanying snow screenshot shows straight edges enclosing the player's piece of ground. These are the reference views for the lighting, trail and weather checks.

The same stock map, fixed camera, posed character and lamp toggle let us separate the lamp's contribution from the original textures and baked light. At the white fixture, the near shoulder gained about 54 green levels in Vulkan and 11 in Rend2 on a 0–255 SDR scale. Farther away the gains were about 3 and 1. The adjacent blue fixture also added blue to both the model and nearby plaster. A distant control patch stayed the same.

The circular yellow patches on the outdoor plaster are present in the original baked lightmap. In the tested view, toggling the enhanced lamps changed the affected patch by less than one color level on average. Enhanced noon sunlight reduced the clipped highlights. A local replacement for the baked lighting on those surfaces would allow further art direction without changing the rest of Tatooine's exposure.

With Ichigo in the courtyard, Vulkan previously drew the classic projected silhouette over the animated shadow. In a fixed strip of ground at his feet, 3,154 pixels darkened by more than 50 levels. After the correction, zero met that threshold. Turning off the animated caster still changed 3,870 pixels by more than two levels.

The benchmark checks dry and settled views of the courtyard, ship and distant roofs, a covered passage, and a return to the first viewpoint. Both enhanced backends loaded 57,823 eligible triangles in 1,014 visibility batches. The triangles come from the stock map and inherit its material flags, normals, light grid and shelter. Airborne detail is evaluated around the view. Ground accumulation uses the weather clock for the entire map.

In a fixed crop of settled snow, igniting a green saber added about five green levels on Vulkan and eight on Rend2 after accounting for the response of bare sand. The added light disappeared when the saber was sheathed and returned when it was ignited again.

Neighboring sand triangles now sample shelter at the same world coordinates. Along the ship, the 95th-percentile change across the old seam dropped from 43 to 4 blue levels on Vulkan and from 24 to 2 on Rend2. The covered sand remained dry, and exposed sand kept its previous coverage within a tenth of a color level.

In a Rend2 close-up taken with the clock frozen, toggling runoff changed 85.3% of the pixels in a patch of exposed plaster by more than five RGB levels and drew vertical tracks on the wall. Re-enabling runoff reproduced the original frame exactly. Advancing the clock moved the water. In the sheltered room, the same tests changed zero pixels.

On Tatooine, rain darkens absorbent clothing and produces a localized highlight on wet armor that follows the posed model and the local light. In a fixed view of the T-800, increasing the wetness setting from 35% to 100% raised the plate highlight from about 7 to 21 levels on Vulkan and from 19 to 59 on Rend2. In the sheltered recovery test, the average difference between the wet-material switch being on and off fell below 0.05 levels. Snow on a character still changes its lighting. Accumulation with visible thickness on individual shoulders, sleeves and armor plates needs a separate surface treatment.

The renderer prepares these materials when a damp actor first needs them. If both character weather effects are off, the renderer skips tracking new moisture. With character snow enabled, it can retain moisture from rain and show it when wet materials are enabled under cover. Use `ffa3_actor_materials.py --verify-first-use` with a renderer and output directory to check when those materials load.

The interface checks covered 4:3, 16:10, 16:9 and two ultrawide layouts. The camera retained the character's proportions at 32:9, and the trail sliders responded at both aspect extremes. On ultrawide displays the controls still span the screen. Narrowing their layout requires matching changes to the drawing, mouse coordinates and translated text.

### Frame times and multiplayer checks

The following measurements used the unmodified Tatooine map at 2560×1440 SDR on an RTX 4070 Laptop GPU. Each sample covered 720 frames with a player standing by the ship and four stock bots fighting on the map. The player's saber was ignited, the sun was fixed at noon, world and character shadows were enabled, and adaptive quality was off. Frame intervals include pacing. Client work and Vulkan GPU time measure different parts of the same frame and should not be added together.

| Renderer and weather | Average client work | 99th percentile frame interval | Average GPU time |
| --- | ---: | ---: | ---: |
| Vulkan, clear | 1.60 ms | 9.30 ms | 2.06 ms |
| Vulkan, blizzard | 2.22 ms | 9.04 ms | 2.54 ms |
| Rend2, clear | 2.63 ms | 9.31 ms | — |
| Rend2, blizzard | 3.19 ms | 9.15 ms | — |

During development, eagerly preparing the wet-character materials brought the Vulkan blizzard run down to about 49 FPS even with character wetness off. Preparing these materials when a damp model needs them restored the four-bot route to about 125 FPS. These runs used the Custom effects preset with fixed settings. High-end preset performance at other resolutions needs a separate measurement. The player guide includes the steps for a Cinematic comparison. [Tatooine test route](Weather-and-Effects.md#try-the-tatooine-benchmark)

These measurements cover a stationary view after the map and bots have warmed up on one machine. Loading hitches, HDR display output, other adapters and busy public matches need their own runs. The repeatable route is in `tests/compatibility/weather/ffa3_benchmark.py` with `--profile-gameplay --bots 4`. Its storm check also compares the open courtyard with an enclosed passage and verifies that the sound mixer receives thunder after a flash.

To compare renderers against the same fight, run the benchmark once with `--record-demo`, then pass its `actorframe.dm_26` to each renderer with `--replay-demo` and a fresh output directory. Playback uses the recorded positions and measures 720 frames during a blizzard. The four-bot live route also measures the cost of running the local game server.

A fresh Windows client connected after a separate dedicated server had switched from a blizzard to clear skies with melting off. It received 84.45% retained snow. With the same camera on the courtyard floor, enabling the layer added about 21 red, 25 green and 24 blue levels. Turning it off again restored the first ground sample exactly.

The packaged Linux dedicated server and a fresh Windows Vulkan client also passed the same test together through a private local tunnel. Both reported 92.63% snow under clear skies. Enabling the layer increased the sand sample by 24 red, 39 green and 56 blue levels. The repeated bare-ground capture was identical. Disabling Server weather cleared both advertisements in a separate Linux host check. A previous 1.21 host still used the original weather message. Private base and JA+ connections exercise the compatibility clients. An online session with two independent beta testers is still needed to verify discovery, consent, and the view on each player's own machine.

### Decisions before extending coverage to another map

| Requested appearance | What this benchmark establishes | Further work |
| --- | --- | --- |
| Fixture light on players and scenery | Blue and white fixture contributions can be toggled and measured separately on the original BSP. | Author a replacement lightmap for the clipped plaster if the stock painted-in lighting is to be removed. |
| Dark fabric and shiny wet armor on one character | Both renderers recognize authored fabric, metal and armor tags. Hollow Ichigo's pants, Blood Chains' cloth and chains, and the T-800's human clothes and endoskeleton also have explicit assignments. | A model that combines cloth and metal on a single untagged mesh needs an artist's material mask to distinguish those areas. |
| Snow disturbed by boots | Foot contacts and overlays use the original collision surface. | A displaced snow mesh would need to stay visual-only to preserve movement and demo compatibility on stock servers. |
| Puddles under complex architecture | The surface simulation provides wetness, standing water and foot contacts. | Check reflected architecture around occluders and at grazing angles before calling the puddle a room-accurate reflection. |
| Indirect light in shade | Local fixture spill, the light grid and original baked indirect illumination work together. | A fully dynamic indirect-light pass needs a separate quality and frame-time comparison in the same room. |
