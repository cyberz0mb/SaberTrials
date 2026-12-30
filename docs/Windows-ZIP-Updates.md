# Windows beta update

To update an existing Windows beta 1.11 or 1.16 Full or Lite installation to **1.20**, use **SaberTrials-Windows-Fix.zip**. For a first installation, use one complete 1.20 edition.

1. Close Saber Trials and any local dedicated server using its files.
2. Open your Jedi Academy installation. In Steam, select **Manage → Browse local files**.
3. Extract the Fix into **GameData**, alongside the existing **base** and **SaberTrials** folders. Allow matching game files to be replaced. Keep a copy of any tournament presets you edited.
4. Launch **SaberTrials.x86_64.exe** from **GameData** and check that the startup label reads **beta-1.20**.

Existing offline translation models carry over. Individual language packs can be added to the same GameData folder. Full includes all supported language models.

## Building the update

`tools/Package-Client-Lite.py` records a compact file index for each edition in
`dist/beta-zip-history`. Keep that folder on the packaging machine. When the next
version is packaged, the script compares both editions against the versions in
`RELEASED_BASELINES` in `tools/beta_fixes.py`. Add a version there once it has
actually gone out to testers. Internal builds can have local indexes without
becoming update baselines. The script replaces `dist/private-beta/Fixes/SaberTrials-Windows-Fix.zip`
after verifying the patch against those file lists.

On a fresh packaging machine, import the Full and Lite archives for each
previously distributed Windows beta starting at 1.11. Pass their paths together
to `python tools/beta_fixes.py` after creating the target releases. With those
indexes available, rebuild the single download with:

```text
python tools/beta_fixes.py
```

Include all distributed revisions when a version number was reused. The builder
compares each edition's file sizes and ZIP checksums before and after applying
the update. It verifies the compressed payload before publishing it locally.
If a future update needs to remove an obsolete file, migrate an existing
configuration, or replace different content for each edition, the shared Fix
reports which file needs separate handling.
