# Saber Trials launcher updates

Start the Windows player from the GameData launcher or the Saber Trials shortcut. When an eligible release appears on the official [GitHub releases page](https://github.com/cyberz0mb/SaberTrials/releases), the launcher offers to download it. Choose **Yes** to install it and reopen the launcher. The first startup after installation shows the published release notes. Choose **No** to play the installed version. Offline players can start as usual.

Existing players whose launcher predates this feature can extract **SaberTrials-Launcher-Update.zip** into **GameData** once, then open **SaberTrials.x86_64.exe** there. A new installation requires Jedi Academy and the Saber Trials client. The launcher reads the installed game version and only offers a later release built for that starting version. Command-line and dedicated server launches skip the interactive update check.

## Publishing a Windows update

1. Verify the cumulative Full/Lite Fix against each supported starting release with the packaging tools. Use the target release's original engine and assets.
2. Run the following with the Fix path, target version, and one `--from-version` option per verified starting version. The builder uses the x64 Windows .NET Framework compiler, MSVC, CMake, and Inno Setup.

   ```text
   python tools/Package-Windows-Update.py --fix SaberTrials-Windows-Fix.zip --version 1.20 --from-version 1.19 --output release
   ```

3. Attach **SaberTrials-Windows-Update.exe** to the official GitHub release. Use the exact asset label printed by the builder, such as `Windows update from 1.19`. Tag the release with its numeric version, `v1.20`, or `beta-1.20`. Write player-facing changes in the release body. The launcher displays these notes after installation.
4. Include the corresponding source and notices with the release. Publish when the installation and restart have been verified. Drafts stay out of the anonymous release feed.

The launcher checks the download size and GitHub's SHA-256 digest before starting the installer. The installer checks the installed game's version and retail asset files, waits for the launcher to exit, and preserves existing configuration files. Windows may ask for permission when the game is installed in a protected folder.
