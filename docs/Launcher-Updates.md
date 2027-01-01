# Saber Trials updates

When a new version is out, the main menu shows what changed and offers **Update now** or **Later**.

- **Update now** downloads the update inside the game and shows its progress. The game then closes, installs the update and opens again by itself. **Cancel** stops the download at any time and changes nothing.
- **Later** closes the prompt until the next time the game starts. A small reminder stays on the main menu. Click it, or press **U**, to open the prompt again.

Settings, server presets, downloaded maps and other added files are kept. Windows asks for permission when the game is installed in a protected folder. Without a connection, the game starts as usual and shows no prompt. The check only runs on the main menu, never during a match, and dedicated servers skip it.

If the download fails, is damaged or is canceled, nothing in the game folder changes. The new files are unpacked beside the game first and then swapped in together. If a file is in use, the previous version is put back and the game opens again. After a crash or power cut, the launcher puts the previous version back the next time it starts.

Players on beta 1.21 and older see the earlier question before the game starts. They get the new prompt after installing one update that includes it. Players whose launcher predates updates can extract **SaberTrials-Launcher-Update.zip** into **GameData** once, then open **SaberTrials.x86_64.exe** there.

## Publishing a Windows update

1. Verify the cumulative Full/Lite Fix against each supported starting release with the packaging tools. Use the target release's original engine and assets.
2. Run the following with the Fix path, target version, and one `--from-version` option per verified starting version. The builder uses the x64 Windows .NET Framework compiler, MSVC, CMake, and Inno Setup.

   ```text
   python tools/Package-Windows-Update.py --fix SaberTrials-Windows-Fix.zip --version 1.20 --from-version 1.19 --output release
   ```

3. Attach **SaberTrials-Windows-Update.exe** to the official GitHub release. Use the exact asset label printed by the builder, such as `Windows update from 1.19`. Tag the release with its numeric version, `v1.20`, or `beta-1.20`. Write player-facing changes in the release body. The game shows these notes in the prompt and after installation. Use a short bulleted list.
4. Include the corresponding source and notices with the release. Publish when the installation and restart have been verified. Drafts stay out of the anonymous release feed.
5. Right after publishing, run the command below. It lists the versions that are offered the release, and says why when nobody is.

   ```text
   python tools/Check-Release-Update.py
   ```

The updater downloads only from this repository's releases over HTTPS. It checks the size and GitHub's SHA-256 digest before starting the installer. The installer checks the installed version and the retail asset files, and waits for the game to close.

## Source and tests

The prompt is in `development-source/update-prompt`, and the updater in `development-source/windows-launchers`. `tests/packaging/startup_update.py` runs the updater, installer and launcher on Windows against a small stand-in game. `tests/update-prompt/preview.cpp` draws the prompt to PNG files.
