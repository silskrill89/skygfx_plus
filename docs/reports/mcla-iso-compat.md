# MCLA Xbox 360 ISO — compatibility / extraction readiness

Status: docs-only probe report. Lane: `docs-only` (read-only probes; single new file). Write scope: `docs/reports/mcla-iso-compat.md` only. No source/INI/build/resource edits, no game data written to the repo.
Snapshot: 2026-12-25T19:48Z. Tree: `C:\Dev\shaisse_hub\skygfx_plus` (`24d911a`).

Inputs read: `docs/reports/rusty-mcla-scaffold-analysis.md`, `docs/reports/larecomp-scaffold-analysis.md`, `docs/plans/mcla-sa-definitive-edition-plan.md` (§7, §10 W08/W13, §14 D1/D6), `docs/reports/world-W08-archive-lister.md`; `tools/asset/list_xarchive.py` (probe path read).

Evidence labels: **[V]** verified in this run (read-only probe of `K:`); **[F]** format fact from the reports/plan prose; **[UNVERIFIED]** not proven against a real MCLA archive; **[OPEN]** pending.

---

## 1. ISO re-probe (this run)

| Check | Result |
|---|---|
| Path | `K:\C22167221459861C74BD18B65940C9DB.iso` |
| Exists / size | yes, **6,570,151,936 B** (matches the earlier stated full size) **[V]** |
| mtime (UTC) | `2026-12-25T19:41:36Z` **[V]** |
| Lock | **READABLE** — exclusive-write handle not required; read open succeeded (`[IO.File]::Open(...,'Open','Read','ReadWrite')`) **[V]** |
| vs W08 B1 | W08 saw an in-progress dump of `3,581,747,200` B and refused to touch `K:` (`docs/reports/world-W08-archive-lister.md:175`). The dump has since grown to the full size and the previous lock is gone. **[V]** |

Raw bytes (bounded reads only, read-only; no write to `K:`) **[V]**:

| Offset | Content |
|---|---|
| `0x0` | `58 53 46 1A 00 04 00 00 00 8C 9C 87 01 ...` → ASCII `XSF\x1a` (dumper/volume header, unknown vendor — **[UNVERIFIED]**) |
| `0x8000` | `01 43 44 30 30 31 01 ...` → ISO 9660 primary volume descriptor magic `CD001` |
| `0x10000` | `MICROSOFT*XBOX*MEDIA` (20 B) — the Xbox media magic the W08 probe tests (`tools/asset/list_xarchive.py:74-75`, `docs/reports/world-W08-archive-lister.md:27`) |
| `0x10014` | `0x001AE8C9` (1,763,529) — header field, meaning **[UNVERIFIED]** |
| `0x10018` | `0x00000800` (2048) — consistent with a 2048-byte ISO block size **[F/INF]** |
| `0x1001C` | `0x0FF97300` (268,006,144) — candidate root-table offset **[UNVERIFIED]** |
| `0x10020` | `0x01CA1D36` (30,022,966) — candidate root-table length **[UNVERIFIED]** |
| `0x10024` | `0x00000001` |

### 1.1 `tools/asset/list_xarchive.py` results **[V]**

`--probe --json` (exit **0**):

```json
{ "probe": { "path": "K:\\C22167221459861C74BD18B65940C9DB.iso", "size": 6570151936,
  "kind": "xiso", "xiso_magic": true, "rpf3": null,
  "note": "Xbox 360 XISO media magic present at 0x10000; embedded RPF/xarchive partition listing is unsupported in this spike (no ISO filesystem parser)" } }
```

Non-probe listing (exit **3**, by design — `docs/reports/world-W08-archive-lister.md:69,179`):

```
error: [iso_unsupported] K:\C22167221459861C74BD18B65940C9DB.iso: ISO container detected
(Xbox 360 XISO); embedded RPF/xarchive partition listing unsupported in this spike
```

### 1.2 Head-of-image scan for the file table **[V]**

Bounded scan of bytes `0x0..0x11000000` (272 MiB) for ASCII markers:

| Marker | Hits |
|---|---|
| `default.xex` | **0** |
| `xarchive` | **0** |
| `MICROSOFT` | 2 — `0x10000` and `0x107EC` (the latter inside the ISO 9660 descriptor area) |
| `XSF` | 6 (`0x0` and five scattered matches) |

The two candidate header offsets (`0x1001C` → `0xFF97300`, `0x10014` → `0x1AE8C9`) were read (4 KiB each) and contain **no plaintext names** — the content looks like compressed/encrypted data. **[UNVERIFIED]** whether that is because (a) the header fields are not the root-table offset/length I assumed, (b) the XSF directory table is stored compressed/obfuscated, or (c) this is a partition-offset image (the `XSF\x1a` header and ISO 9660 PVD at `0x8000` differ from a plain Xbox-1 XISO). **This is the first technical unknown to settle before any extractor work** (§4 step 2).

**Readiness verdict: the ISO is now fully present and openable, the `MICROSOFT*XBOX*MEDIA` magic is confirmed, and the existing lister is ready — but it can only identify the container. Real listing is still blocked: (1) no ISO/XSF filesystem parser exists in this tree (W08 B5), and (2) even past that, the retail RPF3 TOC is AES-256 encrypted (W08 B2).**

---

## 2. Expected Xbox 360 XISO / XGD structure, and what listing/extracting each piece requires

### 2.1 Layered picture **[F]**

1. **Disc image (XGD2/XGD3 or repacked XISO)** — a partition-offset image. At the game-partition head there is a filesystem header; the Xbox media magic `MICROSOFT*XBOX*MEDIA` sits at `0x10000` and is the identity test (`tools/asset/list_xarchive.py:74-75`; `docs/reports/world-W08-archive-lister.md:27`). Xbox 360 XSF-family images carry a root directory table (offset/length) that leads to 2048-byte-block file entries (`default.xex`, `xarchive_*.rpf`, data files). **No file table has been read yet in this repo** (`docs/reports/world-W08-archive-lister.md:179` **[OPEN]**).
2. **Game files**: `default.xex` (XEX2 executable), `xarchive_*.rpf` + `xarchive_cache.rpf` (RPF3 archives) — the file set LARecomp/rusty-mcla expect (`docs/reports/larecomp-scaffold-analysis.md:24`, `docs/reports/rusty-mcla-scaffold-analysis.md:53`; `docs/plans/mcla-sa-definitive-edition-plan.md:72`).
3. **Inside each `xarchive_*.rpf`** — **RPF3**, 20-byte LE header (`'RPF3'`, TOC size, entry count, 0, `0xFFFFFFFF`), TOC at offset 2048, 16-byte entries + name heap; file entry `{hash, size, (offset/2048)<<11 | resourceType, flag}`; directory entry `{hash, 0, 0x80000000|firstChild, childCount}`; children sorted by hash; bit31=resource, bit30=LZX-compressed (`docs/reports/larecomp-scaffold-analysis.md:221`, `docs/plans/mcla-sa-definitive-edition-plan.md:228`, `docs/reports/world-W08-archive-lister.md:25`).
4. **AES-256-ECB encrypted TOC.** Retail RPF3 TOCs are AES-256 ECB encrypted (`docs/reports/larecomp-scaffold-analysis.md:221,376`; `docs/reports/rusty-mcla-scaffold-analysis.md:84`; `docs/reports/world-W08-archive-lister.md:66,176`). The W08 lister **does not decrypt** and fails cleanly at plaintext root-entry validation (exit 1, `CorruptArchive: root entry is not a directory; TOC is encrypted or not plaintext RPF3`).
5. **Inside the RPF3**: file payloads (tune text, localisation) and **RSC5** resource wrappers (`.xrsc`, `.xct`/`.xcs` sectors, `.xtd`/`.xtl` textures, drawables type 6/63) — magic/type/flag, `0x0FF512EF` XCompress marker, LZX stream, virtual+physical segments with absolute pointers (`docs/reports/larecomp-scaffold-analysis.md:222,377-380`).

### 2.2 What each step needs (gaps)

| Step | Current state in this tree | What is needed | Evidence |
|---|---|---|---|
| Identify the ISO | done — probe `kind=xiso` exit 0 | none | `tools/asset/list_xarchive.py:512-519`; §1.1 above |
| List ISO filesystem (find `default.xex`, `xarchive_*.rpf`) | **not implemented** — `iso_unsupported`, exit 3 | clean-room XSF/XISO filesystem parser: header root-table offset/length → directory-entry walk (`0xFF`-terminated names, sector-relative child pointers). Must first resolve the §1.2 header-field ambiguity. No code from rusty-mcla/CodeX may be copied (GPL-3.0-only / no licence) | `docs/reports/world-W08-archive-lister.md:69,179`; `docs/reports/rusty-mcla-scaffold-analysis.md:36,84`; `docs/plans/mcla-sa-definitive-edition-plan.md:227` |
| Read an RPF3 TOC (plaintext) | done — lister validated on synthetic fixtures (31 PASS) | real-archive confirmation of name-heap mapping (W08 B3) | `docs/reports/world-W08-archive-lister.md:132-148,177` |
| Read an RPF3 TOC (retail, AES-256 ECB) | **not implemented** — no key handling, not invented | an AES-256-ECB implementation (stdlib-clean) + a **runtime-supplied key source** the operator explicitly approves (W08 B2, open); or a plaintext RPF3 input | `docs/reports/world-W08-archive-lister.md:66,176`; `docs/reports/larecomp-scaffold-analysis.md:376` |
| LZX inflate entry payloads | not implemented (lister is metadata-only) | clean-room LZX inflate (libmspack-style prose; XMem/LZX per RSC5) | `docs/reports/world-W08-archive-lister.md:67`; `docs/reports/larecomp-scaffold-analysis.md:223`; `docs/reports/rusty-mcla-scaffold-analysis.md:85` |
| RSC5 resource parse | not implemented | segment decompress + pointer relocation, then per-type parsers (sector 304 B AABB+name, `.xtd`/`.xtl` textures, drawables type 6/63) | `docs/reports/larecomp-scaffold-analysis.md:222,377-380`; `docs/reports/rusty-mcla-scaffold-analysis.md:89` |

### 2.3 What the reference projects prove is *possible* (not reusable code)

| Project | What it has | Licence / reuse posture |
|---|---|---|
| `holdmysocks/rusty-mcla` | `formats` crate: **XGD2 ISO**, RPF3, RSC5/LZX, DDS/JPEG, SCO (AES+zlib), string tables, AVM1, RAGE parsers (`docs/reports/rusty-mcla-scaffold-analysis.md:36`); `install` pipeline: validate ISO (fast checks + SHA-256, required files/archive count) → extract → convert → manifest/verify/repair with resumable stages (`:39,:53-55`); CLI `ls/rpf/extract/install/...` (`:38`). **The only reference that covers ISO → RPF3 → resource end-to-end.** | **GPL-3.0-only** (`:9-10`) → code/tables/scripts **not copyable**; use as a pipeline-shape checklist only (`:121-122,:135`). |
| `mzzvxm/LARecomp` | `aes256.cpp`, `rpf3.cpp`, `rsc5.cpp`, `lzx_native.cpp`, `xcompress.cpp` prove formats are fully decoded (`docs/reports/larecomp-scaffold-analysis.md:223`); modloader template-rewrite approach (`:56`) | GPL-3.0-only + additional terms → whole-project relicensing if copied; clean-room by default (plan D1, `docs/plans/mcla-sa-definitive-edition-plan.md:516`; `docs/reports/larecomp-scaffold-analysis.md:90`) |
| `Foxxyyy/CodeX.Games.MCLA` | RPF3 (crypto/file/manager), RSC5, `Files/*` codecs, includes `XsfFile.cs`/`XmdFile.cs` etc. | **No `LICENSE` file → all-rights-reserved**: format-facts reference only, never code (`docs/reports/larecomp-scaffold-analysis.md:95,243`) |
| Public prose | RPF3/RSC5 layouts, XMem/LZX, XISO magic, IMG/DFF/TXD knowledge | usable for clean-room implementations (`docs/reports/larecomp-scaffold-analysis.md:97`) |

There is **no maintained drop-in public MCLA extractor** — CodeX is a research viewer, LARecomp a recompiler (`docs/reports/larecomp-scaffold-analysis.md:386`).

---

## 3. What MCLA data would feed skygfx_plus, and under which rules

### 3.1 Mapping: MCLA data → skygfx race/world layers

| MCLA data (source in user's archive) | Container/format | Target skygfx layer | Difficulty | Evidence |
|---|---|---|---|---|
| Tune/career text: `tune/career/RubberBandTune00..10`, `Parts.gtun`, `exterior.gtun`, `tune/vehicle/vehicleNNNN.lst`, `*.xml` | RPF3 plain files (no RSC5) | race class/rubberband tables; `race/classes.ini` | **Low — best first target** | plan `:228`; larecomp `:171`; plan `:217-219` |
| Localisation string tables, keys `game/Race/<District>/<Type>/<id>` → race/event/district naming grammar | string table (`strtbl`) | race id grammar (`area/district/mode/slug`), district/event inventory | Low–Medium | larecomp `:121,125`; plan `:217,228`; rusty `:87` |
| Script objects `.sco` (encrypted/compressed → plain), race/checkpoint logic | SCO (AES+zlib) | event definitions, route/checkpoint anchors — **not promised** | Medium–High | rusty `:86,93`; larecomp `:374-375`; plan `:220,232` |
| City sectors `.xct`/`.xcs`, `grmCitySector` 304 B (AABB + name), road material/road network resources | RSC5 | district/zones inventory, anchors, road material names (`worldZoneEnable`, `world_assets`) | High (names/AABBs: Medium) | plan `:222,281`; larecomp `:378`; rusty `:89,123` |
| Textures `.xtd`/`.xtl` (DXT1/3/5, CTX1, A8R8G8B8, L8) | RSC5 texture dictionary → DDS | texture-by-name overrides (`skygfx_assets/<pak>/`), BYO-local | Medium (CTX1/swizzle hard) | larecomp `:380`; plan `:266-268` |
| Drawables type 6 / 63 (cars, props, wheels) | RSC5 drawable (meshes, shader group, skeleton) | DFF conversion for cherry-picked props → rung-2 gate | **High / XL** (whole district: infeasible on current evidence) | larecomp `:379`; plan `:242,281` |
| Audio/video | not exposed in CodeX tree | **out of scope** | High | larecomp `:383` |

The four first outputs the lister is chartered to produce (tune list, `game/Race/...` localisation inventory, sector names/AABBs, road material names) are `docs/plans/mcla-sa-definitive-edition-plan.md:229,413,371`.

### 3.2 Binding rules this mapping must obey

- **BYO, local only.** Anything converted from the user's own MCLA copy is produced by a tool the user runs into their own game folder; never committed, shipped or packaged (plan pillar 7 `:54`; §7.2 `:227-232`; §7.4 rule 1 `:249`). Repo never receives extracted game bytes, and tests use synthetic fixtures only (`docs/plans/mcla-sa-definitive-edition-plan.md:292`; `docs/reports/world-W08-archive-lister.md:9`).
- **Clean-room, no GPL / no CodeX code.** No LARecomp/rusty-mcla/CodeX source, tables or scripts copied (plan `:73,227`; larecomp `:90,95`; rusty `:9-10`). D1 default is clean-room (plan `:516`); operator decision only (`larecomp:439`).
- **Tools stay out of the ASI.** User-run Python 3 stdlib in `tools/asset/` and `tools/race/` (`tools/asset/list_xarchive.py`, future `tools/race/import_xarchive.py`), never shipped in `skygfx.asi` (plan `:227,288,292,387,440`).
- **Fails closed.** Without a copy the tools exit cleanly and the game ships authored data only (plan `:232`); every zone/pack has an off switch (`worldZoneEnable`, `worldAssetPackEnable`, `betaRestoreEnable`, `legacyFaithful`; plan `:284,486`).

---

## 4. Compatibility checklist, risks and next concrete steps

### 4.1 Checklist (current state)

- [x] ISO complete on disk — 6,570,151,936 B, mtime 19:41:36Z **[V]**
- [x] ISO readable — lock released **[V]**
- [x] `MICROSOFT*XBOX*MEDIA` magic at `0x10000`; `list_xarchive.py --probe` → `kind=xiso`, exit 0 **[V]**
- [x] ISO `XSF\x1a` header (`0x0`) and ISO 9660 PVD (`0x8000`) observed **[V]**
- [ ] **ISO file table parsed** (locate `default.xex`, `xarchive_*.rpf`) — **BLOCKED**: no XSF/XISO parser; header field ambiguity (§1.2)
- [ ] **RPF3 TOC decrypt** (AES-256 ECB) — **BLOCKED**: no key source / no decryption (W08 B2)
- [ ] **LZX inflate / RSC5** — not implemented (Phase 2)
- [ ] Real-archive confirmation of RPF3 name-heap mapping (W08 B3)
- [ ] Four first outputs (tune list, race keys, sector AABBs, road materials) — blocked on the above
- [ ] M3/D11 go/no-go — still **HOLD** (`docs/reports/world-W08-archive-lister.md:182`)
- [x] No writes outside `docs/reports/mcla-iso-compat.md`; nothing written to `K:`; no game bytes in repo **[V]**

### 4.2 Risks

| # | Risk | Note |
|---|---|---|
| R1 | ISO header layout unresolved: `0x10014`/`0x1001C`-style header fields did not yield a plaintext directory table, and `XSF\x1a` at `0x0` does not match a plain Xbox-1 XISO layout. A wrong offset assumption wastes an extractor cycle. | settle by reading header facts from public docs before writing code (§4.3 step 2) — **[OPEN]** |
| R2 | RPF3 TOC is AES-256-ECB; without a key the real `xarchive_*.rpf` cannot even be listed | needs an explicit operator decision on how the key is supplied at runtime (W08 B2); no key may be hardcoded/invented (`docs/reports/world-W08-archive-lister.md:176`) |
| R3 | Licence contamination: rusty-mcla (GPL-3.0-only) and CodeX (no licence) contain working code for every layer — an eager implementation copying any of it relicenses the whole project | clean-room rule, D1 (`docs/plans/mcla-sa-definitive-edition-plan.md:516`; `docs/reports/larecomp-scaffold-analysis.md:427`) |
| R4 | Scope balloon: RPF3/RSC5/SCO/XMem + many RAGE resource types (`docs/reports/rusty-mcla-scaffold-analysis.md:143`) | keep the ladder: lister → text/tune/localisation → textures → one prop, never whole district (`docs/plans/mcla-sa-definitive-edition-plan.md:240-242,281`) |
| R5 | `list_xarchive.py --probe` reads up to 128 KiB only and the ISO is on `K:` (slow/removable media) | any deeper scan should stay bounded and read-only |

### 4.3 Next concrete steps (ordered, each still docs/tooling only)

1. **Record the ISO fingerprint** (already exercised): `--probe` output captured in §1.1; re-run if the file mtime changes and confirm size stability across two reads before treating the dump as final. — *cheap, read-only.*
2. **Resolve the XSF header layout from public prose** (not code): confirm what `0x10014/0x10018/0x1001C/0x10020` mean and why `0x0` is `XSF\x1a` (not an Xbox-1 XISO). Produce a short spec note; **no code dump, format facts only**.
3. **Implement the ISO/XSF directory lister in `tools/asset/list_xarchive.py`** (or a sibling `tools/asset/list_iso.py`) — clean-room, stdlib, read-only: header → root table → directory entries → print `default.xex` + `xarchive_*.rpf` rows. Synthetic fixture first. This lifts W08 B5.
4. **Then, and only then, attempt real RPF3 TOC read** — will hit the AES blocker; open the D-level decision for how the user supplies the key at runtime (W08 B2) before writing decryption code.
5. **Once tune/localisation files are reachable** (plain files after LZX inflate): deliver the four W08 outputs, which is the actual M3/D11 go/no-go evidence (plan `:371,413`).
6. **W09/documentation hygiene**: keep every output under a user-local out dir; log what was skipped; no repo writes.

---

Fix type: docs | Duration: 2026-12-25T19:44Z-2026-12-25T19:52Z | Files: docs/reports/mcla-iso-compat.md
