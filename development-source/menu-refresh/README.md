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
