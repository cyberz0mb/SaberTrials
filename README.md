# Saber Trials

Saber Trials is an open-source Jedi Academy multiplayer overhaul built on
OpenJK. It expands competitive saber play for newcomers and longtime players.

- **Saber combat:** Configurable Saber Trials and Original JKA rules, timed
  guards and counters, and the Orange single-saber style alongside Blue,
  Yellow and Red. Choose a ready stance and dominant hand in your profile.
- **Competition:** Duel series, single-elimination tournament brackets and
  team match statistics. Ranked menus and a local rating ledger are implemented;
  there is no live ranked ladder.
- **Multiplayer:** Worldwide server discovery, search, direct connect and Quick
  Match recommendations. The client supports text chat, optional local
  translation, controllers and an on-screen keyboard.

**Beta 1.20** adds channel-based chat, live portrait framing and signed-in staff match controls. [Read the changelog](docs/CHANGELOG.md).

The current source also includes [Match Rules](docs/Match-Rules.md),
[PUG and Ladder](docs/PUG-and-Ladder.md), [multi-team TFFA](docs/TFFA-Teams.md),
and [client compatibility options](docs/Client-Compatibility.md). On Windows,
[Vulkan](docs/Vulkan-Renderer.md) is available alongside Vanilla and Rend2.

Both Windows editions include Polish, Dutch, Swedish and Finnish menus and keyboards. Full also includes all offline chat models. Returning players can use the smaller Windows update. [Update instructions](docs/Windows-ZIP-Updates.md) · [Language settings](docs/Universal-Translator.md).

Use a legal Jedi Academy installation and keep Saber Trials separate from
`GameData/base`. Online play requires compatible client and server builds.

## Beta 1.21 (in development)

`mp/ffa3` (Tatooine) is the graphics benchmark for 1.21. Try a blizzard from the courtyard, look across at an exposed roof, then move under cover. The same stock map works with the classic client. [Weather and effects guide](docs/Weather-and-Effects.md#try-the-tatooine-benchmark)

New Windows profiles start with **Vulkan**. **Setup → Graphics** shows the settings for your selected renderer. Vulkan and Rend2 offer local time of day, adjustable sun shadows, weather, dust, and motion for rigged hair, tails and clothing. [Development changelog](docs/CHANGELOG.md) · [Renderer guide](docs/Vulkan-Renderer.md)

In **Setup → Graphics → Lighting**, adjust how far light from map fixtures travels and how strongly it lights nearby walls and characters. Under **Shadows**, you can set whether lamps, world geometry and characters cast shadows and adjust sun shadow softness.

The 1.21 preview includes outdoor rain and snow, surface and lens effects, and a private test of opt-in weather sharing. Players can follow a friend's weather while keeping their own graphics quality. [Weather and effects guide](docs/Weather-and-Effects.md)

The **Solar Renderer** in Sun JK, developed by Sol (Sol-Vulpes) and contributors, inspired how colored lamps light characters and how shadows soften away from their casters. Sun JK also inspired our chat lettering. Saber Trials 1.21 implements these effects in Vulkan, Rend2 and its own chat system. [Solar Renderer](https://github.com/Sol-Vulpes/SJK/blob/sjk-v2026.1204.1/docs/rendering.md) · [Sun JK contributor credits](https://github.com/Sol-Vulpes/SJK/blob/sjk-v2026.1204.1/CREDITS.md)

On Tatooine, **Setup → Graphics → Lighting → Light sources → Ray-traced bounce** adds a second source of light to a room. For example, a blue fixture can light a plaster wall, which in turn casts a softer blue tint onto nearby surfaces and characters. Choose **Manual** to adjust the indirect light strength. Compatible Vulkan GPUs trace the rays in hardware. Other Vulkan GPUs use the same calculation on the CPU. A profile saved with the retired Solar preview opens in Vulkan.

Devoted (Dadunito)'s work on ray-traced lighting for Jedi Academy and the Sun JK team's work on indirect light inspired this feature. Saber Trials implements the ray queries, material response and integration with animated models in its own Vulkan renderer. The retired preview's adapted shadow filter retains its original credits. [DevoJK](https://github.com/Dadunito/DevoJK) · [DevoQ3Map2](https://github.com/Dadunito/DevoQ3Map2) · [Sun JK](https://github.com/Sol-Vulpes/SJK) · [Archived preview credits](development-source/solar/README.md)

## Where to start

| What you need | Where to start |
| --- | --- |
| Play in a tournament | [Host and player instructions](docs/Tournament-Playtest.md) |
| Manage chat and music | [Match chat](docs/Match-chat.txt), [ignore players](docs/Player-Ignore.md), [Windows music player](docs/Music-Player.md) |
| Launch or play | [Windows launcher](tools/launchers/README.md), [server browser](docs/Worldwide-Server-Browser.md) |
| Build or contribute | [Windows source checkpoint](docs/WINDOWS-BUILD-CHECKPOINT.md), [contribution guide](CONTRIBUTING.md) |
| Host | [Server administration](docs/ADMIN_GUIDE.md), [Linux build guide](docs/Linux-Server-Upload.md) |
| Create content | [Enhanced maps](docs/Enhanced-Map-Support.md), [enhanced models](docs/Enhanced-Character-Model-Support.md), [weapon DLC](docs/Weapon-DLC-README.md) |
| Review changes | [Changelog](docs/CHANGELOG.md) |

Sun JK’s **Solar Renderer**, developed by Sol (Sol-Vulpes) and contributors, inspired Saber Trials’ work on soft sunlight shadows and colored light from lamps and sabers. An earlier Saber Trials preview adapted Sun JK’s directional shadow filter. [Upstream filter and authors](https://github.com/Sol-Vulpes/SJK/blob/98822803cd7aba5ac2f5caebed3770d885e7e24d/crates/sjk-viewer/src/sun_visibility.wgsl) · [Solar Renderer](https://github.com/Sol-Vulpes/SJK/blob/sjk-v2026.1204.1/docs/rendering.md) · [Sun JK credits](https://github.com/Sol-Vulpes/SJK/blob/sjk-v2026.1204.1/CREDITS.md)

Devoted (Dadunito)'s work on ray-traced lighting for Jedi Academy maps and the Sun JK team's work on indirect light inspired Saber Trials' Vulkan lighting research. Saber Trials developed its own ray queries and surface-color bounce for that work. [DevoJK](https://github.com/Dadunito/DevoJK) · [DevoQ3Map2](https://github.com/Dadunito/DevoQ3Map2) · [Sun JK](https://github.com/Sol-Vulpes/SJK)

Saber Trials is an unofficial community project. See the [GPLv2 license](LICENSE.txt)
and [third-party credits](CREDITS.txt).
