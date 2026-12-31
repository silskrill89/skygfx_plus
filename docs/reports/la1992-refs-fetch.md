# LA 1992 References Fetch Report

## Objective
Populate structured 1992 LA reference images into `K:\art\refs\la\1992_refs\<folder>` with `manifest.jsonl` + `REFERENCES.md`, using open sources (no Wikimedia API hammering), including >=5 water refs.

## Output Location
- `K:\art\refs\la\1992_refs\` (folders: police, civilian, fire_riot, landmarks, streets, vehicles, signage, water, other)
- Manifest: `K:\art\refs\la\1992_refs\manifest.jsonl` (20 records)
- Ledger: `K:\art\refs\la\1992_refs\REFERENCES.md`

## Counts Per Folder
| Folder | Count |
|---|---:|
| police | 4 |
| civilian | 2 |
| fire_riot | 5 |
| landmarks | 2 |
| streets | 2 |
| vehicles | 0 |
| signage | 0 |
| water | 5 |
| other | 0 |
| **Total** | **20** |

## Water Refs (>=5)
1. `water/Santa_Monica_Pier_22944807230.jpg` — Santa Monica Pier (22944807230), CC BY 2.0, CucombreLibre (Flickr/Wikimedia Commons), https://commons.wikimedia.org/wiki/File:Santa_Monica_Pier_(22944807230).jpg
2. `water/Venice_Beach_Los_Angeles_CA_01_cropped.jpg` — Venice Beach, Los Angeles, CA 01 (cropped), CC0 1.0, Blake Everett (Wikimedia Commons), https://commons.wikimedia.org/wiki/File:Venice_Beach,_Los_Angeles,_CA_01_(cropped).jpg
3. `water/Los_Angeles_River.jpg` — Los Angeles River, CC BY 2.0, Flickr user kla4067 (Wikimedia Commons), https://commons.wikimedia.org/wiki/File:Los_Angeles_River.jpg
4. `water/Port_of_Los_Angeles.jpg` — Port of Los Angeles, CC BY-SA 3.0, Wknight94 (Wikimedia Commons), https://commons.wikimedia.org/wiki/File:Port_of_Los_Angeles.jpg
5. `water/Venice_canal_2013-05-18.jpg` — Venice canal 2013-05-18, CC BY-SA 3.0, Spartakos (Wikimedia Commons), https://commons.wikimedia.org/wiki/File:Venice_canal_2013-05-18.JPG

## Sources Used
- **Wikimedia Commons direct downloads** (`upload.wikimedia.org` / `thumb.wikimedia.org`) — no API hammering; used for riot/landmark/water images with recorded license/artist/source page.
- **Commons API (minimal, batched)** — 2 single batched `imageinfo` calls for metadata lookup only (gentle; not hammered).
- **Openverse API (discovery only)** — used to locate openly-licensed 1992 LA riot / landmark candidates; hit 429 rate limits after a few queries, then stopped.
- **Web search + webfetch** — used to find specific Commons file pages and confirm license/author metadata.
- **Existing local refs** — 7 pre-existing files from `K:\art\refs\la\police` and `K:\art\refs\la\civilian` copied/classified into structured tree (license/provenance unknown; marked `unknown-local-ref`).

## Provenance / Classification Notes
- Each manifest row includes: `folder`, `title`, `license`, `artist`, `credit`, `source_page`, `download_url`, `sha1`, `provenance` (query/source trail), `reason`, `gta_tags`, `gta_landmarks`.
- Existing local refs were classified by filename/folder context: 3 police, 2 civilian, 2 fire_riot.
- Downloaded refs classified by direct GTA SA <-> LA correlation (riot event, landmark, water/terrain).

## Blockers / Limits
- **Wikimedia Commons rate limiting (HTTP 429)**: repeated 429s on direct image downloads and Openverse searches. Backed off; did not hammer. 4 planned landmark/water downloads failed after retries (Griffith Observatory, LA City Hall, Watts Towers full-size, Venice canal panorama). Watts Towers later succeeded via thumbnail URL (1 gentle retry).
- **Openverse 429**: stopped after initial discovery batch.
- **Commons file 404**: `Roof_Koreans_and_ROK_Veterans_(1992_Los_Angeles_Riots).jpg` URL returned 404 (skipped).
- **vehicles/signage/other empty**: no safely verifiable, openly-licensed 1992-specific vehicle/signage refs collected within rate-limit/budget constraints; folders created for structure.
- **Local refs license unknown**: 7 pre-existing local files have no verifiable license metadata; kept as local references only, marked `unknown-local-ref` in manifest.

## Clean-Room / Safety
- No game assets used/copied. Only open/publicly-licensed web sources + existing local refs.
- All downloaded files < 10MB (largest: Venice canal 6.0MB).
- Write scope respected: only `K:\art\refs\la\1992_refs\` and this report.
