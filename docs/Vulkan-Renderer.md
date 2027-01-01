# Vulkan renderer

The Windows renderer loads classic and enhanced maps and draws STCOS1 high-detail
characters with `r_enhancedModels 1`. An author can use the same BSP and character
packages for Vulkan and Rend2. The validation report covers both Vulkan geometry
cache settings and records the tested limits. [Vulkan validation](Vulkan-Validation.md)

In the beta 1.21 development build, new Windows profiles and profiles saved with the retired Solar preview start with Vulkan. Existing Rend2 and Vanilla selections are respected. If Vulkan initialization fails, the client can open with its last working OpenGL renderer.

## Using the installed renderer

Open **Setup → Graphics** and select **Vulkan**, **Rend2** or **Vanilla**. The available settings change as soon as you make a selection. Choose **Apply changes** and confirm to switch renderers. On **Display**, the **Auto** preset considers your graphics adapter, available memory, CPU and resolution. **Quality** enables Vulkan bloom, high-detail character meshes where supplied, and colored light from nearby visible sources on animated characters. **Balanced** and **Performance** reduce the rendering cost.

### Motion blur

Turn on **Motion blur** under **Setup → Graphics → Display**. It blurs what moves on your screen: the view when you turn, and characters running past. The HUD, your own character and lightsaber blades stay sharp, and a still view is unchanged. It needs Vulkan and post-processing, which Setup turns on for you, and works on any server.

`r_motionBlurShutter` sets the length in milliseconds of movement (8). `r_motionBlurCamera` (0.5), `r_motionBlurCharacters` (3) and `r_motionBlurPlayer` (0.1) set the strength for the camera, other characters and your own. `r_motionBlurSamples` (12) trades smoothness for speed.

### Soft smoke and fire

With **Soft smoke and fire** (`r_softSprites`), smoke, fire, explosions and flashes fade out where they meet a floor, wall or character. **Smoke picks up light** (`r_smokeLight`) colors smoke by the light in the room and by sabers and explosions close to it. Both are on by default under **Setup → Graphics → Display** and work on any server. Soft edges need post-processing (**Setup → Graphics → Lighting → Sun & glow**).

### Best-quality screenshots

`screenshot_max` takes one picture in the best quality. To take it with a key, choose one for **Best-quality screenshot** under **Controls**. The game draws the same moment many times, each time moved by a fraction of a pixel, and puts the results together. Edges come out smooth, and textures and models have their full detail. The game stops for a moment while it does this, and none of your settings change. Pictures are PNG files in the usual `screenshots` folder. `screenshot_max name` gives the picture a name.

Photo Mode uses the same quality. To go back to ordinary pictures, turn off **Best-quality Photo Mode** under **Setup → Capture** (`r_maxShotPhotoMode`). **Best-quality picture size** (`r_maxShotScale`) makes pictures 1 to 4 times the size of your screen. Automatic means twice the size for screens up to 2560 x 1600, and the same size for larger ones. `r_maxShotSamples` (16) sets how often each pixel is drawn.

### Ray-traced bounce

Open **Setup → Graphics → Lighting → Light sources**. Turn on **Ray-traced bounce**, which is off by default and needs **Indirect lighting**. In rooms with many lamps it can cost a large share of your frames. It runs on every map with glowing lamps or an open sky, and shows best beside colored walls. To try it, load Tatooine (`mp/ffa3`). In the room with blue trim, look at plaster beside the fixture or walk a light-colored character past it. In the courtyard, move the sun using **Fixed** to see which surfaces can reflect sunlight into shade. Existing baked light also contributes to the scene.

Saber Trials traces one diffuse reflection from static map surfaces. It samples their diffuse colors, follows lamp rays to those surfaces, and checks sunlight against visible sky. The reflected light reaches nearby world surfaces and posed characters. Changes to lamp reach or sun direction update the cached lighting. Vulkan 1.2 devices with hardware ray queries can do the intersection work on the GPU. A CPU triangle tracer handles other Vulkan devices and transparent openings in masked textures. [Tatooine lighting research and credits](../README.md#beta-121-in-development)

Under **Graphics → World & weather**, choose Map default, Off, Light rain, Rain or Snow. Rain splashes on solid ground and ripples on water. Snow settles for 3–5 seconds, then melts. Exposed lightsabers steam and hiss when struck by rain or snow. **Airborne dust** controls drifting motes independently of precipitation.

On Vulkan and Rend2, **Sun position** offers **Map**, **Fixed** and **Cycle**. Fixed lets you place the sun using a 24-hour clock. Cycle starts at that time and takes ten minutes to complete a day. Under **Graphics → Shadows**, adjust **Sun shadow strength** to change the contrast of moving shadows. Lighting baked into map textures stays in place.

In **Graphics → Lighting → Light sources**, enable **Emissive lamp lights** and **Per-pixel model lighting** to let a map's glowing fixtures light walls and characters. **Lamp reach** at **400%** uses the normal fixture radius. **Lamp light intensity** at **100%** uses the normal brightness. On **Shadows**, enable **Lamp shadows** for walls, grates, doors and players to block this light. During a match, hold a slider to preview it in the room where you're standing. [Lighting and shadow reference](Enhanced-Graphics-Study.md#december-4-lamp-and-shadow-reference)

**Fog density** ranges from 0 to 100 on Vulkan and Rend2. At 0 you see the map's original atmosphere. Try 25 for light haze, 55 for mist or 90 for thick fog that obscures distant players. Nearby lights and ignited sabers cast colored halos into the mist. You can adjust fog independently of precipitation using the slider or the console command `r_stFogDensity 55`.

Hold and drag **Fog density** or a slider under **Setup → Camera** to fade the menu out and see the change across the whole screen. During a match you see your current position on the map. From the main menu you see your character in a practice scene with a distant opponent. Release to return to the same slider. **Apply changes** saves the result. **Cancel changes** restores your previous settings.

**Character motion** allows separate control over tail and garment movement. [Character motion](Character-Motion.md)

## HDR displays

In **Setup → Graphics → Display**, select Vulkan and set **HDR display output** to **Auto**. On Windows enable **Use HDR** for the display where you play. The Vulkan renderer selects floating-point scRGB or 10-bit HDR10 when the display and driver offer it. On an SDR screen it selects SDR. Enter `r_stHDROutput` in the console to see the active signal.

**HDR reference white** adjusts the brightness of ordinary white surfaces and interface text. **HDR peak brightness** controls bright effects. Auto uses the peak Windows reports when it is usable, with a 400-nit fallback. Screenshots and videos recorded by the game use SDR. Rend2's separate **HDR lightmaps** setting controls baked map lighting.

## Trying the graphics preview

Open `dist/graphics-preview/Launch Graphics Preview.lnk` for a local preview using the installed maps and models. Its separate profile starts with Vulkan, light rain and enhanced characters. Open **Setup → Graphics** to change the renderer or these settings.

If Vulkan cannot initialize, the candidate tries the last successful OpenGL renderer, then Vanilla. The requested `cl_renderer` value is retained. The Renderer row's help reports the active fallback and failure reason; console variables `st_activeRenderer` and `st_rendererError` provide the same information. Startup recovery covers missing/incompatible modules and initialization errors. Runtime device loss is not a promise of seamless recovery during a match.

The preview stores its settings in `dist/graphics-preview/profile`. These visual effects run on the player's PC.

## Architecture and reference audit — November 16, 2026

The current client loads renderer DLLs through `GetRefAPI` and shared import/export tables. The installed OpenGL modules use renderer API 12 plus Saber Trials extensions for chat, poses, and saber locks. The UI uses the existing setup catalog and draft/apply/recovery flow. GLSL and precompiled SPIR-V belong to the optional Vulkan module; no existing OpenGL shader system was replaced.

The source baseline is `dist/server-browser-01`, preserving the latest browser client, region selection, and installed emote/controls/translation work. Its engine/frontend source receipts are verified before copying. Existing installed game, cgame, Vanilla, and Rend2 binaries are reused without rebuilding. The local installation is not a published release or a replacement of the older source checkpoint.

| Reference | Finding and decision |
|---|---|
| [OpenJK Vulkan PR #1330](https://github.com/JACoders/OpenJK/pull/1330) | Open, unmerged proposal. Reuse its renderer and six platform/build/import changes, pinned to `c78118a5812cd67dea24276fa07258e94b9172d8` in JKSunny/EternalJK. It is the closest match to OpenJK's module architecture. |
| [JKSunny Vulkan](https://jksunny.github.io/) | Same renderer family; credits Quake3e, vkQuake3, and Kenny Edition. Not a separate independent implementation to combine with the PR. Preserve its README and attribution. |
| [DevoJK](https://github.com/Dadunito/DevoJK) | Describes a first beta built on JKSunny/EternalJK Vulkan PBR, with DevoGI additions. Not used as the baseline: GI/PBR would widen the rendering and content changes beyond this task. |
| Existing local work | No preexisting selectable Vulkan module was found in the current client. Existing renderer-specific Saber Trials additions needed explicit porting; simply dropping in an upstream DLL is incompatible. |

The Vulkan module requires a module-specific API 13 handshake and `STVulkan_TryBeginRegistration` export. Old OpenGL modules continue using API 12. An upstream Vulkan DLL lacking the extension is rejected before calling its API. Initialization exceptions remain inside the Vulkan DLL, release partial resources, and return a failure to the engine. Map changes keep the device/window alive; repeated shutdown and full video restarts are handled separately.

Ported compatibility includes Unicode chat/menu uploads, MVP pose serialization, saber-lock poses, mirrored animation sampling, enlarged Ghoul2 handle/surface pools, safe copied caches, GLM preflight, enhanced BSP bounds/draw surfaces, cosmetic meshes, and skin bounds checks. Dynamic Unicode images use individually reclaimable GPU allocations instead of leaking space in the map texture arena on every resize.

## Native resolution and visual limits

The tested path uses native output resolution (`r_renderScale 0`, `r_ext_supersample 0`). It renders world and UI at that resolution. The inherited spatial scaling/supersampling controls are not DLSS and are not offered as new UI features. They do not provide the separate scene reconstruction and output-resolution UI composition needed for DLSS.

Existing model and map packages generally do not need Vulkan-specific versions. The renderer must interpret their JKA images and shader scripts. The material compatibility update preserves ordinary color/alpha stages when installed Rend2 add-ons include `ormMap`, `normalMap`, or `normalScale`: Vulkan consumes those enhancement parameters without applying them, instead of rejecting the entire material. This is standard-appearance compatibility, not Vulkan PBR/normal-mapping support. See [the material fix and verification](Vulkan-Material-Compatibility.md).

The upstream renderer still lists caveats around AVI capture, surface sprites with VBO enabled, reversed-depth decals, supersampled font scaling, and saber/shadow sorting. VBO, supersampling, and reversed depth are not enabled by this integration. Distortion/refraction behavior is incomplete upstream (`SetRefractionProperties` is empty); force-effect visual parity needs further work. Do not assume Rend2-specific post-processing controls have equivalent Vulkan implementations. Existing settings and values are retained, but complete cross-renderer visual parity has not been established.

## DLSS research and remaining implementation

Official public releases checked at implementation time were [DLSS SDK 310.9.16](https://github.com/NVIDIA/DLSS/releases/tag/v310.9.16) and [Streamline 2.14.16](https://github.com/NVIDIA-RTX/Streamline/releases/tag/v2.14.16), both dated October 16, 2026. NVIDIA describes this as its DLSS 4.5 generation. These are research pins, not hardcoded feature versions in the client. Recheck supported stable releases when implementation begins.

The [Streamline integration guide](https://github.com/NVIDIA-RTX/Streamline/blob/v2.14.16/docs/ProgrammingGuide.md), [DLSS guide](https://github.com/NVIDIA-RTX/Streamline/blob/v2.14.16/docs/ProgrammingGuideDLSS.md), [manual hooking guide](https://github.com/NVIDIA-RTX/Streamline/blob/v2.14.16/docs/ProgrammingGuideManualHooking.md), and [official Vulkan sample](https://github.com/nvpro-samples/vk_streamline) provide an appropriate supported route. The current renderer has no correct temporal motion-vector/history pipeline. Linking an SDK and exposing Quality/Performance toggles would not produce correct DLSS.

Required follow-up work:

1. Separate scene render targets from presentation size, then composite HUD, chat, menus, crosshair, and text after reconstruction at output resolution. Support resize, MSAA resolve, HDR/color-space handling, and a native bypass.
2. Track stable object identities and previous/current camera, object, and Ghoul2 bone transforms. Produce accurate motion for animated players, weapon/saber attachment motion, projectiles, and camera-relative weapons; exclude jitter from the motion convention supplied to the SDK.
3. Supply matching depth, motion vectors, camera constants, subpixel jitter, exposure/pre-exposure, and correct resource states and lifetimes. Treat alpha particles, glow, saber trails, and newly visible surfaces explicitly rather than giving them invented zero motion.
4. Reset temporal history on map/renderer changes, teleports, respawns, camera cuts, and resolution/mode changes. Validate disocclusion and fast silhouettes against native output in recorded combat sequences.
5. Load verified NVIDIA components only when the optional feature is requested. Query adapter, driver, Vulkan extension, SDK, and individual feature support. Obtain supported optimal render sizes/modes at runtime, then offer only valid Off/Quality/Balanced/Performance/DLAA choices. A missing DLL or unsupported GPU must retain the native Vulkan path.
6. Validate stability, ghosting, UI clarity, memory, frame pacing, and measured input-to-photon latency across supported RTX hardware before enabling any default. Keep simulation, server collision, and network timing independent of rendering jitter and display frames.

### Reflex and Frame Generation

The NVIDIA Vulkan sample demonstrates Reflex and Frame Generation integration as separate features. Reflex needs supported runtime capability checks and correctly placed simulation/input/render/present markers; it is not an arbitrary FPS limiter. It remains a possible follow-up after measuring the existing client loop.

Frame Generation needs its own hardware/API/support evaluation, presentation handling, resource tagging, latency markers, and UI treatment. Supported configurations differ from Super Resolution. No FG implementation or default enablement is included; competitive latency has not been measured. DevoGI, PBR, ray reconstruction, and advanced lighting remain separate projects.

## Licenses and redistribution

The imported OpenJK/Quake-derived renderer carries GPL version 2 notices. Retain authorship, the upstream README, license texts, modification notices, and corresponding source/build material when distributing binaries. The pinned source archive and complete prepared engine/frontend trees are retained locally. The archive SHA-256 is recorded in `development-source/vulkan/upstream.json` and verified before extraction.

The bundled Khronos Vulkan headers identify `Apache-2.0 OR MIT`; preserve those notices and the chosen license terms. The bundled modified `stb_dxt.h` carries its own BSD 2-Clause text (not the license of a different modern stb release). Existing SDL, OpenAL, fonts, and other client dependencies retain their existing obligations. Licensed Jedi Academy assets and third-party maps are referenced from the local installation, not copied into a new renderer release.

Streamline's framework uses MIT terms, the Vulkan sample uses Apache 2.0, and NVIDIA DLSS binaries have a separate [NVIDIA RTX SDK license](https://github.com/NVIDIA/DLSS/blob/v310.9.16/LICENSE.txt). These are distinct licenses. No NVIDIA proprietary DLLs are downloaded or bundled here. Compatibility of a distributed GPL-2.0 client/module with proprietary NVIDIA components requires a specific licensing assessment and any necessary permissions; optional loading alone does not establish that permission. This checkpoint is not clearance to redistribute a combined DLSS build.

## Build, checks, and evidence

From the project root, using Python, CMake, and Visual Studio 2026 x64:

```powershell
python tools/Build-Vulkan.py prepare
python tools/Build-Vulkan.py engine
python tools/Build-Vulkan.py vulkan
python tools/Build-Vulkan.py ui
python tools/Check-Vulkan.py --scenario scene
python tools/Check-Vulkan.py --scenario custom
python tools/Check-Vulkan.py --scenario intel
python tools/Check-Vulkan.py --scenario restart
python tools/Check-Vulkan.py --scenario missing
python tools/Check-Vulkan.py --scenario incompatible
python tools/Check-Vulkan.py --scenario no-driver
python tools/Check-Vulkan.py --scenario profile
python tools/Check-Vulkan-Network.py
python tools/Check-Vulkan-Settings.py
python tools/Check-Vulkan-Materials.py --models ichigo_hollow/default denji/default leia/default
python tools/Stage-Vulkan.py
python tools/Install-Vulkan.py install
python tools/Check-Vulkan-Installed.py
python tools/Install-Vulkan.py verify
```

The builder independently targets engine, Vulkan, and UI, verifies the pinned baseline and candidate trees, and records binary hashes against the source receipt. Vulkan is off by default in CMake. The existing dependency checkpoint is `dist/handedness-baseline-06/deps`; no Vulkan SDK install is required to compile the supplied headers/SPIR-V or run with a supported system driver.

Checks use isolated executable/profile directories and loopback networking. They assert that the renderer remains active at the end of gameplay, not merely in the initial menu. Early runs exposed an unintended fallback during map transitions; those superseded runs are retained as debugging evidence and do not validate the final candidate. The stage receipt selects only checks matching the final source and binary hashes.

Opt-in profiling commands are `st_profileFrames 600` for client work/frame intervals and `r_vkProfileFrames 600` for Vulkan GPU timestamps. Both default to zero and stop automatically. Work time is wall-clock time inside `CL_Frame`, including driver waits; it is not pure CPU execution time. GPU timestamps cover submitted frame work and exclude presentation scanout; results are read after existing fences without adding a measurement wait. Frame intervals describe application pacing, not input latency. Memory sampling records process working set/private commit; adapter memory figures are not interchangeable with per-process GPU allocation.

See `Vulkan-Validation.md` for the actual final checks, measurements, visual observations, and untested cases. AMD, older NVIDIA hardware, Linux/macOS, long sessions, full custom-content coverage, public/hosted multiplayer, and end-to-end input latency remain outside the verified scope until tested.

## Authored files

- `development-source/vulkan/`: pinned upstream metadata; platform/build patch; Saber Trials renderer compatibility patch; overlay; safe renderer loading/initialization; Unicode upload adapter; optional frame profiling.
- `tools/Build-Vulkan.py`, `Check-Vulkan.py`, `Check-Vulkan-Suite.py`, `Check-Vulkan-Network.py`, `Check-Vulkan-Settings.py`, `Stage-Vulkan.py`: reproducible source/build/check/staging helpers.
- `tools/Install-Vulkan.py`, `Check-Vulkan-Installed.py`: verified installation with transaction backups and checks of the actual installed client using a disposable profile.
- `tests/vulkan-native/`: display-recovery and bounded frame-statistics checks against the prepared candidate headers.
- `tools/launchers/development/Play-SaberTrials-Vulkan-Test.cmd`: isolated opt-in launcher.
- This document and `docs/Vulkan-Validation.md`: audit, limits, licensing, and observed evidence.

Generated source trees, binaries, screenshots, logs, and receipts live in `dist/vulkan-01`. No existing unrelated development changes are included in a commit or overwritten by this task.
