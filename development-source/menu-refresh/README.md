# Menu refresh

The modern look of the Saber Trials menus: every main menu and pause menu page, the menu sounds and the transitions.
The Classic menu theme draws exactly as before.

- `overlay/codemp/ui`: changed files of the menu module, for the `ui` overlay of the Windows source kit.
  `SHA256SUMS` lists them.
- `assets`: art, lettering and sounds. Packed as `zzzzzzzzzzzzzzzzzz_sabertrials_menu_refresh.pk3`.
- `menu_art.py` and `scifi_sounds.py` draw the art and make the sounds.

Main parts: `ui_st_refresh.inc` (colors, motion, drawing), `ui_st_shell.inc` (page frame, buttons, tiles),
`ui_st_places.inc` (where the controls of each menu file sit), `ui_profile_modern.inc` and
`ui_st_profile_modern.inc` (Player Profile and Appearance).

The update prompt (`development-source/update-prompt`) goes on after the overlay with `stage_update_prompt.py`.

On top of a match:

- `engine`: changed files of the client engine, for the `engine` overlay: the vote prompt (`cl_st_vote.inc`), the new
  chat look (`cl_focus_chat.inc`) and what both draw with (`cl_st_glass.inc`, one picture made by `hud_sheet.py`).
- Inspecting a hilt (`ui_st_saber_flight.inc`) plays the Force pull and push sounds of the player's own game.

`python stage.py SOURCE` puts both overlays into an extracted Windows source kit and updates its `overlays.json`.
It stops if a kit file is newer than the one the change was made from.
