# DLC library

Open **DLC library** in the Windows multiplayer main menu while disconnected. You can also press **D** or the controller’s top face button. The library lists PK3 packages in the installation and profile copies of `base` and `SaberTrials`. Changes to a shared `base` folder also affect other Jedi Academy clients using that installation.

Select a category, then drag the scrollbar, use the mouse wheel, or browse with the arrow and Page Up/Down keys. Click **Search DLC** or press **Ctrl+F** to filter by filename, category, location, or state. Searching for `conflict` shows overlaps. The library lists optional packs only. Retail game archives and required Saber Trials packages are protected. Use the state selector to find disabled or removed items.

Click a package name to select it. Tick boxes or use Ctrl+click to select individual packs, Shift+click for a range, or Ctrl+A for all current results. With the list focused, Ctrl+arrow moves the keyboard cursor and Space toggles its checkbox. Changing the category, state filter, or search starts a new selection. The action buttons apply to the selection. Remove and Recycle each ask for one confirmation showing how many packs you chose.

The green circled check means enabled. The red circled X means disabled. Hover over a yellow **Conflict** to see the other pack, a shared file, and which pack supplies the loaded copy. If several packs overlap, use the wheel over **Conflict** to see each one. **Inspect shared files** opens the full list. Hover over **File error** for the reason, or use **Check file** to verify the selected archive’s contents.

| Action | What happens |
| --- | --- |
| Disable | Keeps the file in its folder and adds `.disabled` to its name. Enable restores the original name. |
| Remove | Moves the package into `SaberTrials/Removed DLC`. Installed and profile content use their respective Saber Trials folders. |
| Restore | Returns a removed package to its original folder and preserves its previous enabled or disabled state. If a file of the same name is there, the library keeps both files in place. |
| Recycle | Asks for confirmation, then sends the file to the Windows Recycle Bin. Use Windows **Restore** to recover it. |

The client reloads game content after a change. A server-downloaded file can appear as **Unmounted** until a server requests it.

**Inspect shared files** lists virtual file paths supplied by multiple packages. Gold marks the highest-priority loaded PK3 for that path. Smaller priority numbers load first. Texture replacements and high-resolution add-ons often share paths intentionally. A disabled or removed pack shows which loaded packages already supply its files. The list covers PK3 paths. Loose files, shader definitions with different filenames, and server-enforced package lists can also affect what appears in a match.

