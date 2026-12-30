# Profile emblem artwork

The profile gallery contains 130 emblems from the supplied SVG collection across nine categories. Its images and personal-preview title belong in a separate PK3 outside the release staging tree.

## Native lookup

`emblem_catalog.h` defines the shared catalog. ID `0` turns the emblem off. Retired emblems load as Off. Their IDs remain reserved. Store the permanent numeric ID in the profile. Catalog array positions, category positions and filenames can change independently of the saved ID.

Use `STEmblemFind(id)` to look up a known selection. The menu and HUD can call `STEmblemAvailable(id, hasLocalPack)` after checking for the nonempty file named by `ST_EMBLEM_LOCAL_MARKER`. Unknown IDs and unavailable artwork return a null pointer. ID zero has a valid entry and an empty image path. The table includes the player-facing name and category of each emblem.

`path` resolves to the gallery texture. `smallPath` resolves to the matching 32-pixel texture for player names. Both are full, extensionless game shader paths. New gallery emblems are 256-pixel, straight-alpha RGBA PNGs. 

## Rebuilding

Run the following from the repository root with Python, Pillow and resvg-py installed.

```text
python development-source/community/import_emblems.py public
python development-source/community/import_emblems.py local <svg-directory> <local-preview.pk3>
python development-source/community/import_emblems.py proof <local-preview.pk3> <private-review-directory>
```

The public command regenerates the catalog header. The local build takes artwork supplied by its owner. Its audit JSON records each source hash, selected ID, optical correction, caption crop and omission. New sources appear in the audit without changing the existing IDs. The collection includes a circular Q monogram. The O and zero in the circular series have distinct counters and each has a dedicated entry.

The optional `--profile-title-font` argument takes the owner's SF Distant Galaxy Regular TTF and renders the fixed English words “Player Profile.” `ST_EMBLEM_LOCAL_TITLE` identifies the resulting image when present. A local pack built without this argument omits the image. The game uses its normal fonts for player names.

`review_emblems.py` creates an indexed source proof and font specimen sheet in a private review directory. Font review additionally uses fontTools and pypdf to inspect the supplied files. The source proofs, PDFs, TTFs, local PNGs and local PK3 are outside the public build inputs.
