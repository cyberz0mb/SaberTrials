# Saber Trials changelog

## Version 2.0 (in development)

- New versions now appear in the main menu with **Update now** and **Later**. The update downloads inside the game, then the game restarts by itself. If anything goes wrong, the version you have stays in place. Settings are kept. [How updates work](Launcher-Updates.md)
- Added **Custom files on pure servers** under **Setup → Network → Connection**. It turns `cl_pureBaseBypass` on or off, and a change applies the next time you connect. [Details](Client-Compatibility.md#replacement-files-on-pure-servers)
- The game now saves your settings file only when a setting changes, instead of repeatedly while menus were open. Each save is finished before it replaces the old file, so a crash while saving no longer loses your settings.
- Added **Motion blur** for Vulkan, under **Setup → Graphics → Display**. It is off until you turn it on. Fast movement blurs while the HUD and lightsaber blades stay sharp. It runs in your own game, so it works whatever mod the server runs. Based on DevoJK's motion blur by Devoted. [Renderer guide](Vulkan-Renderer.md#motion-blur)
- Smoke, fire and flashes now fade out where they meet floors and walls, instead of ending in a hard line. Smoke also takes the color of sabers and lights near it, and no longer glows in dark rooms. Both are on by default with Vulkan, as **Soft smoke and fire** and **Smoke picks up light** under **Setup → Graphics → Display**. Based on DevoJK's effects by Devoted. [Renderer guide](Vulkan-Renderer.md#soft-smoke-and-fire)
- Added `screenshot_max`, which takes one picture in the best quality, up to four times the size of your screen. Photo Mode uses it too. You can put **Best-quality screenshot** on a key under **Controls**. Based on an idea from DevoJK. [Renderer guide](Vulkan-Renderer.md#best-quality-screenshots)
- **Ray-traced bounce** now runs on every map instead of only Tatooine, and no longer stops the game for seconds when it starts. It is off by default. Profiles that had it saved as on are switched off once. [Renderer guide](Vulkan-Renderer.md#ray-traced-bounce)

## Beta 1.21 (in development)

- Added `cl_pureBaseBypass`, ported from TaystJK. It is on by default and lets PK3s in your `base` folder load on `sv_pure 1` base servers. [Details](Client-Compatibility.md#replacement-files-on-pure-servers)

- Vulkan is the Windows default and replaces the experimental Solar selection. Tatooine's new **Ray-traced bounce** setting lets light from a fixture or the moving sun pick up a surface's color and illuminate nearby geometry and characters. The renderer supports hardware ray queries and a CPU fallback. [Renderer guide](Vulkan-Renderer.md#ray-traced-bounce)

- Tatooine (`mp/ffa3`) is the first graphics benchmark. Vulkan and Rend2 apply snow and rain to exposed map geometry, including distant rooftops. Sandstorms lift sand near the ground, dust storms fill the air with finer particles, and thunderstorms briefly light the courtyard before thunder arrives.
- On Tatooine, wet cloth darkens and wet metal catches nearby light as a character moves. The difference is visible on the T-800's clothing and endoskeleton. Moving into shelter lets the materials dry.
- Fixed the Vulkan graphics recommendation on systems that report limited texture upload sizes and omit their graphics memory size. Players can select Quality and Cinematic manually. The recommendation uses reported capabilities and display resolution, including for newer GPU models.
- On updated Windows and Linux hosts, Server weather on Tatooine carries the settled snow, wetness and standing water across changes in the weather. A player who joins after the storm can receive those conditions alongside the current forecast.
- Fixed a second character-shadow pass that could leave a nearly black silhouette beneath a model on Vulkan. The animated sunlight shadow still follows the model. Saber trail previews and Character effects now have continuous orbit and zoom controls. The workbench separates Saber trails from the White core control.

- Fixed a Vulkan startup crash while loading map textures and a second error that could occur during renderer shutdown.
- The weather preview adds local and host-controlled conditions, outdoor clouds, surface effects and camera droplets. Players choose how much of each effect to render. The Saber Workbench previews trail styles and colors, and Character effects previews disintegration. [Weather and effects guide](Weather-and-Effects.md)
- Shared weather has a private two-player test. A controller offers their weather or accepts a request from a follower. Other players keep their own conditions.

- Setup now groups settings by purpose. Choose Vulkan, Rend2 or Vanilla in Graphics to see the options available on that renderer. Search follows the same selection and takes you straight to a setting.
- Graphics has dedicated Lighting, Shadows, Dynamic weather, Atmosphere, Character details and Textures pages. Vulkan and Rend2 let you set the time of day, cycle the sun, adjust sun shadow strength and add drifting dust. Hold a slider for a full-screen preview.
- Automatic lighting and shadows choose settings for your renderer and hardware and can adapt during play. Switch to Manual to fine-tune the values Auto chose. Existing profiles keep their saved settings when upgrading.
- Fixed the duplicate sun in Tatooine's stock sky when using Fixed or Cycle. Vulkan daylight bloom now lets bright plaster retain its surface detail.
- In Fixed and Cycle sunlight, shadows hold close to an object's feet or base and soften farther away. On Vulkan, posed characters cast shadows on nearby surfaces and sunlight passes through the openings in stationary grates.
- Red, blue and custom-colored sabers cast a softer pool of light on nearby walls. The color follows the blade as it moves. [Graphics study and Sun JK credits](Enhanced-Graphics-Study.md)
- On Vulkan and Rend2, blue trim, red strips and white lamps cast their own colors onto nearby walls and moving characters. Doorways, grates and character silhouettes can block the light. The lamp housing keeps its material and shading.
- **Setup → Graphics → Lighting** includes lamp reach, intensity, per-pixel model lighting and baked indirect fill. **Shadows** includes lamp, world and character shadows, sun shadow resolution, softness and distance. Switch from Auto to Manual to edit the current values. Hold a slider during a match to see its effect in the room.
- Modern channel chat uses sharper lettering at the selected display size, including colored names, incoming messages and the line you are typing.
- Controls now separates Key bindings, Mouse, Controller and Advanced. The speedometer is smaller and sits above the lagometer, clear of the bottom-center portrait.
- New Windows profiles start with Vulkan. The video menu recommends a graphics preset for the player's hardware. Vulkan can send HDR to compatible displays. Rend2 includes fixes for HDR lightmaps. [Renderer guide](Vulkan-Renderer.md)
- Rain splashes on solid ground and ripples on water. Snow settles for 3–5 seconds before melting. Rain and snow hiss and steam on contact with a lit saber.
- A fog density slider lets players adjust visibility from light haze to thick fog. Nearby lights and sabers cast colored halos. Holding a fog or camera slider fades the menu away for a full-screen preview.
- Alien MKX's tail curls during rolls and flips and folds against walls. Ichigo Blood Chains has moving coat panels, jacket fabric and sleeves. [Tail and cloth guide](Character-Motion.md)
- Fixed a Vulkan drawing error that hid pieces of the map when a high-detail player model such as the T-800 was on screen.
- Hollow Ichigo is a new long-hair reference model. His hair follows movement and settles against his back, his loose pants move, and his live portrait frames the mask. The creator package includes the editable Blender scene. [Character motion guide](Character-Motion.md)
- Holding an Interface slider fades the menu away to show the change at gameplay size. Chat previews use the current chat design and sample conversations. Releasing the slider returns to the same setting.
- While a player types, green Aurebesh letters appear above their head. Classic JKA displays its original typing bubble. Opening the pause menu shows a Jedi or Sith holocron, and an idle player gains a blue Force aura. [Player status guide](Player-Status.md)

## Beta 1.20 · December 2, 2026

This update brings together the changes since the 1.15 source snapshot.

### During a match

- Press **Enter** to open chat and **Tab** to switch between Public, Team, Private, Clan and Discord. Each page keeps its history and draft. New messages from other players show a channel label and fade during play. Sending keeps the conversation open. The player guide covers timestamps, scrolling, typing bubbles, key bindings and optional account linking. [Match chat](Match-chat.txt).
- Manual saber block responds while walking or running and stays active through a successful defensive contact while held. The server allows short bursts of chat and retains flood protection.
- Ladder shows the current first-to-ten duel on the HUD. The scoreboard carries the overall standings. Team scoreboards order teams by score, including on supported base JKA and JA+ servers.
- Choose a team from the teams available in the match, up to eight. Spectate and Auto Join remain available. The optional team overlay shows teammates’ health and shields and follows the player’s team.
- Model and skin changes appear while the player is alive. Live portraits face forward between glances, fit the selected skin and helmet, and keep the name under the chin. Choose top right or bottom center and adjust the size. The optional match clock sits at the top center in either HUD theme.
- Classic JKA uses its blue animated selection highlights and has one Profile entry, Advanced Controls under Controls, and access to Advanced Server Rules. **Setup → Interface → Find commands and settings** also searches console commands. [Menu themes](Menu-Themes.md).

### Hosting and compatibility

- Signed-in moderators can bind **Server Management** to pick an installed map or game type, adjust limits, make an announcement and restart a map. Freeze and Ghost are aim-based toggles. Ghost targets the moderator when aiming away from players. RCON password checks report acceptance, rejection, or a missing response. [Staff controls](STAFF_ACCOUNTS.md#match-controls).
- The four-team Linux PUG preset starts on Tatooine City with 32 slots, sabers only, no bots, no health or shield pickups, a frag limit of 31 and a 15-minute time limit. Passed map, restart, game-type and Force-mode votes can apply immediately. [Host setup](Four-Team-PUG-Server.md).
- Updated display-mode selection, wall-run prediction, public-server score handling and adaptive network settings. Players can copy the current automatic connection values into Manual. [Client compatibility](Client-Compatibility.md) and [network settings](Adaptive-Network.md).
- Windows Full and Lite share a small update ZIP for returning players. The dedicated Linux build is a separate host download. [Windows update instructions](Windows-ZIP-Updates.md).

## Beta 1.15 · November 28, 2026

- Type in Polish, Dutch, Swedish or Finnish from the on-screen keyboard. Select the language button to switch mid-message or choose **Auto** to follow the menu language. The layout is remembered across player names, public chat, team chat, private messages and the console.
- Choose any of the four languages in the menus and offline chat translator. Existing Polish chat support carries over. New Dutch, Swedish and Finnish models translate in both directions through English. [Language settings](Universal-Translator.md).
- Windows and Linux hosts preserve accented letters in player names, including **Łukasz**, **Loïs**, **Åsa** and **Väinö**.
- Returning 1.11 testers can apply the 25.47 MB Windows Fix. Full includes every chat model. Lite and updated installations can add individual packs. [Update instructions](Windows-ZIP-Updates.md).

## November 28, 2026

- Open the tournament lobby from Play or the pause menu to register, check
  the bracket and confirm readiness. The Linux tournament host accepts
  individual and team entries. [Tournament guide](Tournament-Playtest.md).
- Use the aim-to-ignore binding or console commands to filter chat. Private
  duels have visibility and sound controls. [Ignore commands](Player-Ignore.md).
- Control local tracks and supported Windows media sessions from the pause
  menu. [Music player guide](Music-Player.md).
- Updated scoreboard statistics and in-game text, movement keycaps, bot
  waypoint handling, and the Windows player and dedicated-server launchers.
- Added the Windows installer definition and packaging tools for the Lite
  and Full editions. [Build instructions](WINDOWS-BUILD-CHECKPOINT.md).

## November 25, 2026

- Added dedicated Block, Attack-timed parries, single-saber feints, and saved
  Match Rules presets. Hosts can configure combat, Force, weapons, bots, and
  map rotation.
- Added PUG queues, Ladder series, and TFFA with up to eight teams. Account
  points require an enrolled server and a matching account service.
- Improved controller detection, menu navigation, chat and translation.
  Added a Classic JKA menu theme and adaptive network settings.
- Expanded compatibility with base JKA, OpenJK and JA+ servers. Added
  player-facing HUD and cosmetic options and updated server-browser population
  display. Rendering and availability depend on the connected server and
  installed content.
- Added Vulkan support for enhanced maps, high-detail character geometry, and
  materials shared with Rend2.
- Added optional anti-script monitoring and enforcement. Hosted verification
  is still needed before using enforcement.

## Earlier November 2026 changes

- Added Worldwide server discovery, search, direct connect and Quick Match
  recommendations based on mode, ping and population.
- Added Orange to the single-saber loadout, with a separate ready-stance
  preference. Added dominant-hand and ready-stance choices.
- Added tournament lobby and bracket controls, reconnect handling and
  substitutions. Added TFFA kills, deaths, K/D ratio and assists. Assists do
  not add team points, and teamkills do not count toward K/D or assists.
- Added match-end highlights and deciding-strike replays, with a skip option
  for each viewer.
- Redesigned Play, Profile, Controls and Setup. Added character search and
  favorites, gamepad navigation, and on-screen text entry.
- Added an emote wheel and optional offline chat translation. Text chat
  includes timestamps and controls for size and opacity.
- Added the Saber Workbench, crystal customization and blade effects.
- Added Enhanced Maps and Enhanced Models support. Added weapon DLC that
  uses stock weapon families and shared ammo, with fallback effects.
- Updated role bots to prefer character personality dialogue. Improved stance
  and handedness compatibility for custom character rigs.

## Core multiplayer changes

- Added configurable Saber Trials and Original JKA combat presets, timed
  parries and counters, and configurable Force and recovery rules.
- Added private duel challenges, Duel series, team-lock votes, match recording
  and spectator tools.
- Added permanent server staff roles and tools for server administration.
