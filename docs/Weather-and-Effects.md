# Weather and visual effects in the 1.21 preview

For a first look, join a map with open sky using Vulkan or Rend2. Open **Setup → Graphics → Dynamic weather**, choose **Client weather**, select **Rain** and apply. Walk outside, then under a roof. Switch to **Snow** to see the rain taper off before flakes start falling.

## Choose whose weather you see

| Choice | What you see |
|---|---|
| Off | Turns off the enhanced weather layer. The map can still have its own effects. |
| Map weather | Follows the map author's weather. |
| Client weather | You choose your own conditions, wind and transitions. You can offer that weather to another player. |
| Server weather | Follows the host's conditions when the host offers this feature. |
| Shared weather | Follows one player after both of you agree. Start or end sharing under **Setup → Network → Shared weather**. |

An existing profile can show **Saved selection**. This carries forward its previous weather preference. Each player keeps their own effects quality, frame-rate target and camera effects while following someone else.

## Share with a friend

1. Join the same server with compatible preview clients. The person controlling the weather chooses **Client weather** and applies their preferred conditions.
2. Both open **Setup → Network → Shared weather**. On a participating Saber Trials host, the player list appears in-game. On Base JKA or JA+, **Find players** is available to participants in the private test.
3. Choose your friend's in-game name. Select **Invite to my weather** to control the weather, or **Request their weather** to follow them. The other player chooses **Accept** or **Decline**. On a legacy server, the panel also shows the selected tester's account name so you can confirm whom you're choosing.
4. The controller can now switch from snow to rain, change the wind or enable cycling. Each participant renders those changes from their own position. A person standing indoors can be dry while their friend outside sees rain.
5. Choose **Leave sharing** to return to your previous weather source. If the controller disconnects, followers return to their own source. Players who never joined keep their own weather throughout.

Shared weather on unmodified Base JKA and JA+ servers is in private testing for 1.21.

## Find an effect

| Open | What to try |
|---|---|
| Graphics → Dynamic weather | Change weather, wind, transitions, cycling, precipitation quality, snow accumulation and puddles. |
| Graphics → Atmosphere | Adjust fog, time of day and outdoor clouds. Try cloud coverage with a clear view of the sky. |
| Graphics → Environment effects | Enable surface wetness, runoff, footprints or character wetness. Change drying and snowmelt rates to see surfaces recover. |
| Graphics → Lens effects | Enable camera droplets, dust and glare. Choose first person, third person or spectator separately. Cinematic capture clears the lens. |
| Graphics → Character effects | Preview disintegration styles on the character, then adjust duration, particles and glow. |
| Saber Workbench → Saber trails | Preview the existing blade color with a new trail. Turn off color sync to choose the trail's own primary and secondary colors. |
| Graphics → Performance | Choose an effects preset or enable adaptive effects and set a target frame rate. Competitive turns off lens effects. |
| Network → Host weather | Hosts can offer synchronized weather, select conditions and limit persistent traces. |

Footprints follow your own steps. Wet surfaces reflect the sky. Neither effect reveals another player's position. Footprints, snow depth and puddles are visual and leave movement and collision unchanged. Surface coverage depends on shelter, slope, local detail and how long conditions have been active.

With melting off, snow you see settle stays on the ground when the controller switches to rain or clear skies. Lowering the snowfall rate slows new buildup. A friend joining midway can reconstruct what has settled since the controller's current weather period began. Snow left over from an earlier period can look different for that friend.

## Console reference

| Command or setting | Use |
|---|---|
| `st_weatherSource 2` | Choose Client weather. Use `0` for Off, `1` for Map or `3` for Server. |
| `st_weatherType <0–9>` | Select Clear, Partly cloudy, Overcast, Fog, Rain, Thunderstorm, Snow, Blizzard, Dust storm or Sandstorm, in that order. |
| `st_weatherTransition <0–60>` | Set the transition time in seconds. |
| `st_weatherCycle 1` | Enable automatic cycling. `st_weatherCycleSeconds` sets the interval from 15 to 3,600 seconds. |
| `st_sharedWeather invite <player>` | Offer your Client weather to the named player. Use the picker if names match. |
| `st_sharedWeather request <player>` | Ask to follow that player's weather. |
| `st_sharedWeather status` | Read the state of your session. The same command accepts `accept`, `decline` and `leave`. |
| `st_effectBenchmark` | Record 720 active gameplay frame intervals. The result shows median and 95th-percentile frame time in milliseconds. |

Server operators can set conditions in a host configuration. [Host weather controls](ADMIN_COMMANDS.md#weather-in-the-121-preview)

## Visual references

Sol (Sol-Vulpes) and the Sun JK contributors inspired the lighting, soft shadows and chat lettering. Saber Trials builds its weather and surface effects into its OpenJK-derived client. [Sun JK](https://github.com/Sol-Vulpes/SJK)

We studied 3D Tudor’s procedural snow and rain for how flakes settle and water drips from exposed edges. [Snow and Ice](https://3dtudor.gumroad.com/l/snow_ice-geonode) · [Procedural Rain](https://3dtudor.gumroad.com/l/Blender_4_Procedural_Rain_Geometry_Node_Pack)

Motion Dreams’ reference packs informed cloud layers, lens highlights and the way fragments leave a dissolving silhouette. [Simple Clouds](https://mdreamslk.gumroad.com/l/simpleclouds) · [Digital Lens Dirt](https://mdreamslk.gumroad.com/l/digitallensdirt) · [Disintegration FXs](https://mdreamslk.gumroad.com/l/disintegrationfxs)

## Visual settings by console name

These are the defaults for a new preview profile. Select a category to see its settings.

<details>
<summary>Dynamic weather</summary>

| Setting | Console name | Default | Choices or range |
|---|---|---|---|
| Weather source | `st_weatherSource` | -1 | -1=Saved selection, 0=Off, 1=Map, 2=Client, 3=Server. Use the player picker for Shared. |
| Weather | `st_weatherType` | 0 | 0=Clear, 1=Partly cloudy, 2=Overcast, 3=Fog, 4=Rain, 5=Thunderstorm, 6=Snow, 7=Blizzard, 8=Dust storm, 9=Sandstorm |
| Intensity (%) | `st_weatherIntensity` | 75 | 0–100 |
| Rain intensity (%) | `st_rainIntensity` | 100 | 0–100 |
| Snow intensity (%) | `st_snowIntensity` | 100 | 0–100 |
| Wind strength (%) | `st_weatherWind` | 25 | 0–100 |
| Wind bearing (degrees) | `st_weatherWindDirection` | 0 | 0–359 |
| Transition (seconds) | `st_weatherTransition` | 3 | 0–60 |
| Weather cycle | `st_weatherCycle` | 0 | 0=Off, 1=On |
| Cycle interval (seconds) | `st_weatherCycleSeconds` | 120 | 15–3600 |
| Weather seed | `st_weatherSeed` | 1 | 0–65535 |
| Rain quality | `r_stRainQuality` | 1 | 0=Low, 1=Medium, 2=High, 3=Ultra |
| Snow quality | `r_stSnowQuality` | 1 | 0=Low, 1=Medium, 2=High, 3=Ultra |
| Particle wind response | `r_stWindInfluence` | 100 | 0–100 |
| Snow accumulation | `r_stSnowAccumulation` | 0 | 0=Off, 1=On |
| Puddles | `r_stPuddles` | 0 | 0=Off, 1=On |
| Puddle density | `r_stPuddleDensity` | 45 | 0–100 |
| Puddle persistence (s) | `r_stPuddlePersistence` | 35 | 1–120 |

</details>

<details>
<summary>Atmospheric effects</summary>

| Setting | Console name | Default | Choices or range |
|---|---|---|---|
| Cloud cover (%) | `st_weatherCloudCover` | 55 | 0–100 |
| Dynamic clouds | `r_stClouds` | 0 | 0=Off, 1=On |
| Replace visible sky | `r_stSkyReplacement` | 0 | 0=Off, 1=On |
| Cloud density | `r_stCloudDensity` | 65 | 0–100 |
| Cloud movement | `r_stCloudSpeed` | 45 | 0–100 |
| Cloud shadows | `r_stCloudShadows` | 0 | 0=Off, 1=On |
| Volumetric clouds | `r_stCloudVolume` | 0 | 0=Off, 1=On |
| Atmospheric scattering | `r_stAtmosphericScattering` | 0 | 0=Off, 1=On |
| Cloud detail | `r_stCloudQuality` | 1 | 0=Low, 1=Medium, 2=High, 3=Ultra |

</details>

<details>
<summary>Environment effects</summary>

| Setting | Console name | Default | Choices or range |
|---|---|---|---|
| Snow build rate (%) | `st_snowBuildRate` | 35 | 0–100 |
| Snow depth limit (%) | `st_snowMaxDepth` | 45 | 0–100 |
| Snow melting | `st_snowMelting` | 1 | 0=Off, 1=On |
| Snowmelt rate (%) | `st_snowMeltRate` | 30 | 0–100 |
| Surface drying (%) | `st_surfaceDryRate` | 35 | 0–100 |
| Surface wetness | `r_stSurfaceWetness` | 0 | 0=Off, 1=On |
| Wetness strength | `r_stWetnessIntensity` | 65 | 0–100 |
| Wall runoff and drips | `r_stRunoff` | 0 | 0=Off, 1=On |
| Wet character materials | `r_stCharacterWetness` | 0 | 0=Off, 1=On |
| Snow on characters | `r_stCharacterSnow` | 0 | 0=Off, 1=On |
| Rain splashes | `r_stRainSplashes` | 1 | 0=Off, 1=On |
| Wet reflections | `r_stReflectionQuality` | 1 | 0=Off, 1=Low, 2=Medium, 3=High |
| Snow footprints | `r_stSnowFootprints` | 0 | 0=Off, 1=On |
| Sand and wet footprints | `r_stSurfaceFootprints` | 0 | 0=Off, 1=On |
| Surface disturbances | `r_stSurfaceDisplacement` | 0 | 0=Off, 1=On |
| Footprint lifetime (s) | `r_stSurfacePersistence` | 12 | 1–120 |
| Interaction density | `r_stSurfaceDensity` | 75 | 0–100 |
| Surface detail | `r_stSurfaceQuality` | 1 | 0=Low, 1=Medium, 2=High, 3=Ultra |

</details>

<details>
<summary>Lens effects</summary>

| Setting | Console name | Default | Choices or range |
|---|---|---|---|
| Camera lens effects | `r_stLens` | 0 | 0=Off, 1=On |
| Weather on lens | `r_stLensWeather` | 1 | 0=Off, 1=On |
| First person | `r_stLensFirst` | 1 | 0=Off, 1=On |
| Third person | `r_stLensThird` | 1 | 0=Off, 1=On |
| Spectator lens | `r_stLensSpectator` | 0 | 0=Off, 1=On |
| Moisture (%) | `r_stLensMoisture` | 55 | 0–100 |
| Dust and sand (%) | `r_stLensDirt` | 35 | 0–100 |
| Light glare (%) | `r_stLensGlare` | 35 | 0–100 |
| Lens highlight bloom (%) | `r_stLensBloom` | 25 | 0–100 |
| Droplet refraction (%) | `r_stLensDistortion` | 20 | 0–100 |
| Persistence (%) | `r_stLensPersistence` | 45 | 0–100 |
| Lens quality | `r_stLensQuality` | 2 | 0=Low, 1=Medium, 2=High, 3=Ultra |

</details>

<details>
<summary>Character effects</summary>

| Setting | Console name | Default | Choices or range |
|---|---|---|---|
| Disintegration style | `st_disintegrateStyle` | 0 | 0=Classic JKA, 1=Ash dissolution, 2=Energy fragmentation, 3=Holographic dissolution, 4=Burning embers, 5=Electrical disintegration, 6=Plasma evaporation, 7=Force dissolution, 8=Pixel fragmentation, 9=Dark energy, 10=Random |
| Effect duration (ms) | `st_disintegrateDuration` | 1100 | 250–3000 |
| Particle density (%) | `st_disintegrateDensity` | 55 | 0–100 |
| Particle size (%) | `st_disintegrateSize` | 100 | 25–225 |
| Glow intensity (%) | `st_disintegrateGlow` | 55 | 0–100 |
| Particle persistence (ms) | `st_disintegratePersistence` | 480 | 50–1500 |
| Environmental interaction | `st_disintegrateEnvironment` | 1 | 0=Off, 1=On |
| Dynamic light | `st_disintegrateLights` | 1 | 0=Off, 1=On |
| Rendering quality | `st_disintegrateQuality` | 2 | 0=Low, 1=Medium, 2=High, 3=Ultra |

</details>

<details>
<summary>Performance</summary>

| Setting | Console name | Default | Choices or range |
|---|---|---|---|
| Effects preset | `st_effectPreset` | 7 | 0=Classic, 1=Competitive, 2=Low, 3=Medium, 4=High, 5=Ultra, 6=Cinematic, 7=Custom |
| Adaptive effects | `st_effectAdaptive` | 0 | 0=Off, 1=On |
| Target FPS | `st_effectTargetFPS` | 120 | 30–360 |

</details>

<details>
<summary>Saber trails</summary>

| Setting | Console name | Default | Choices or range |
|---|---|---|---|
| Trail style | `st_trailStyle` | 0 | 0–12 |
| Match saber color | `st_trailSync` | 1 | 0–1 |
| Primary red | `st_trailPrimaryR` | 64 | 0–255 |
| Primary green | `st_trailPrimaryG` | 176 | 0–255 |
| Primary blue | `st_trailPrimaryB` | 255 | 0–255 |
| Secondary red | `st_trailSecondaryR` | 255 | 0–255 |
| Secondary green | `st_trailSecondaryG` | 78 | 0–255 |
| Secondary blue | `st_trailSecondaryB` | 220 | 0–255 |
| Gradient blend (%) | `st_trailGradient` | 65 | 0–100 |
| Length (%) | `st_trailLength` | 100 | 25–200 |
| Width (%) | `st_trailWidth` | 100 | 5–100 |
| Opacity (%) | `st_trailOpacity` | 80 | 0–100 |
| Persistence (ms) | `st_trailPersistence` | 75 | 15–300 |
| Glow (%) | `st_trailGlow` | 60 | 0–100 |
| Particle density (%) | `st_trailDensity` | 45 | 0–100 |
| Animation speed (%) | `st_trailSpeed` | 100 | 10–300 |
| Trail quality | `st_trailQuality` | 2 | 0–3 |

</details>
