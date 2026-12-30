# Menu themes

Choose **Setup → Interface → Menu Theme**. Saber Trials is the default. Choose Classic JKA and select **Apply changes** to switch immediately. In Classic, open **Setup → Interface** and activate the **Menu Theme** row to return to Saber Trials. **All interface settings** opens the existing settings editor.

Classic uses the installed Jedi Academy multiplayer menus, fonts and artwork. Choose **Profile** on the main or pause menu to edit your player. **Setup → Interface → Saber Trials menus** opens the full set of tools, including the advanced browser and controller settings. **Find commands and settings** searches the client’s console registry, Setup and Controls and lists match and staff commands with their syntax. The console equivalent is `st_find <words>`. **Chat appearance** follows Menu Theme by default and also offers independent Classic JKA and Saber Trials choices. **Back to Classic JKA**, Escape or controller Back on the expanded root returns to Classic. The shared match review uses the Saber Trials layout in both themes.

**Host a Match → Gameplay** chooses the existing Classic JKA or Saber Trials combat preset. Review the match and select **Start this match** to apply it. The menu theme and HUD each have their own preference. Both Windows editions include the listen-server game module and use the existing launcher.

## Implementation

| Source | Responsibility |
| --- | --- |
| `development-source/menu-theme/menu_theme.inc` | Defers menu replacement until input processing finishes, restores the destination, and handles access to the extended menus. |
| `development-source/menu-theme/menu_items.inc` | Adds native controls to the stock menus and a gameplay selector to both host layouts. |
| `development-source/menu-theme/preference.inc` | Loads and saves a single client-owned choice across mod directories. Uses an atomic replacement for `SaberTrials/menu-theme.txt` under the active client home. |
| `tools/menu_theme.py` | Integrates the shared settings catalog, native UI input and rendering, match review, client cvar guards and filesystem lookup into the generated OpenJK sources. |
| `tools/Build-Mod-Compatibility.py` | Applies the integration to the Windows engine and UI before compilation. |
| `tools/Package-Private-Beta.py` | Packages the local game module and the existing client binaries. Lite inherits the same binaries from Full. |
| `tests/compatibility/menu_theme.py` | Exercises both selectors, menu navigation, persisted settings, host combinations and the personal pause UI. |

The client registers `st_menuTheme` as an archived, protected client variable. Valid values are `0` for Classic and `1` for Saber Trials. Local console changes and the settings service can update it. Server and VM setter paths ignore writes to this variable, as do per-mod startup configuration files. The shared preference takes effect before those configurations load.

The frontend loads one menu layout at a time. Its Classic lookup accepts only the two retail menu indexes, menu definitions and the menu header from the installed base asset packs. The usual pure-pack check still applies. Both layouts share the same menu parser, game actions, browser data and match-rule service.

## Testing menu navigation

On Windows, use the Release engine and pass a UI DLL built with `ST_CONTROLS_QA` to `tests/compatibility/menu_theme.py`. The `--udp` option also checks joining a local dedicated server.
