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

Use a legal Jedi Academy installation and keep Saber Trials separate from
`GameData/base`. Online play requires compatible client and server builds.

| What you need | Where to start |
| --- | --- |
| Launch or play | [Windows launcher](tools/launchers/README.md), [server browser](docs/Worldwide-Server-Browser.md) |
| Build or contribute | [Windows source checkpoint](docs/WINDOWS-BUILD-CHECKPOINT.md), [contribution guide](CONTRIBUTING.md) |
| Host | [Server administration](docs/ADMIN_GUIDE.md), [Linux build guide](docs/Linux-Server-Upload.md) |
| Create content | [Enhanced maps](docs/Enhanced-Map-Support.md), [enhanced models](docs/Enhanced-Character-Model-Support.md), [weapon DLC](docs/Weapon-DLC-README.md) |
| Review changes | [Changelog](docs/CHANGELOG.md) |

Sun JK’s **Solar Renderer**, developed by Sol (Sol-Vulpes) and contributors, inspired Saber Trials’ work on soft sunlight shadows and colored light from lamps and sabers. An earlier Saber Trials preview adapted Sun JK’s directional shadow filter. [Upstream filter and authors](https://github.com/Sol-Vulpes/SJK/blob/98822803cd7aba5ac2f5caebed3770d885e7e24d/crates/sjk-viewer/src/sun_visibility.wgsl) · [Solar Renderer](https://github.com/Sol-Vulpes/SJK/blob/sjk-v2026.1204.1/docs/rendering.md) · [Sun JK credits](https://github.com/Sol-Vulpes/SJK/blob/sjk-v2026.1204.1/CREDITS.md)

Devoted (Dadunito)'s work on ray-traced lighting for Jedi Academy maps and the Sun JK team's work on indirect light inspired Saber Trials' Vulkan lighting research. Saber Trials developed its own ray queries and surface-color bounce for that work. [DevoJK](https://github.com/Dadunito/DevoJK) · [DevoQ3Map2](https://github.com/Dadunito/DevoQ3Map2) · [Sun JK](https://github.com/Sol-Vulpes/SJK)

Saber Trials is an unofficial community project. See the [GPLv2 license](LICENSE.txt)
and [third-party credits](CREDITS.txt).
