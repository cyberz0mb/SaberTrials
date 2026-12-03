# Saber Trials changelog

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
