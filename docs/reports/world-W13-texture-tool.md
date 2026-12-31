# World W13 — clean-room texture tool (`convert_texture.py`)

Status: tooling report (W13 retry). Scope: `tools/asset/convert_texture.py`, `docs/reports/world-W13-texture-tool.md`, `docs/reports/world-W13-asset-legal.md` only. No source/INI/build/asset edits; no game data added.

Inputs read: `docs/plans/mcla-sa-definitive-edition-plan.md` (W13/W08/W01), `docs/reports/world-W08-archive-lister.md`, `docs/reports/world-W01-asset-spec.md`, `docs/reports/larecomp-scaffold-analysis.md` §8.

Evidence labels: **[V]** verified in this run; **[F]** format fact from public DDS layout / report prose; **[OPEN]** pending.

## 1. Deliverable

`tools/asset/convert_texture.py` — Python 3 stdlib-only, clean-room texture validator/converter helper. **[V]**

Does:
- Parse/validate legacy DDS headers + mip/payload layout: DXT1/DX1 (BC1), DXT3 (BC2), DXT5 (BC3), and uncompressed A8R8G8B8, X8R8G8B8, A8B8G8R8, X8B8G8R8, A8L8, L8. **[F]** (standard DDS pixel-format/mask layout).
- Source-agnostic raw input adapter: `RAW1DDS0` (project-defined raw container; not a game format) with format codes for BGRA32/X8R8G8B8/A8L8/L8; also accepts `W13TDL01` flat named-DDS container (project-defined, not RAGE .xtd/.xtl).
- Bounded metadata report (`--meta`, optional `--json`) and probe (`--probe`).
- Convert/normalize to SA-compatible DDS descriptors (`--convert IN OUT --overwrite`): pass-through sanitized DXT1/DXT5 (and DXT3 with note), normalize A8R8G8B8/X8R8G8B8, swizzle A8B8G8R8/X8B8G8R8 -> BGRA (A8R8G8B8/X8R8G8B8), normalize A8L8/L8, RAW1->DDS. Mip/layout validated before output.
- Safety/caps: max dim 4096, max mips 16, max DDS 64 MiB, max input 128 MiB, max textures 256 (container), path-safety guard refuses writes inside repo and refuses overwrite of input; atomic output write; no network; no extraction/decrypt/decompress of RAGE assets.

Does NOT do (deferred): RAGE .xtd/.xtl/RSC5 parsing, LZX/AES, CTX1/Xbox360 swizzle, DXT re-encoding/compression, DFF/TXD/COL/mesh conversion, archive extraction, real game-asset handling.

## 2. CLI

```
python tools/asset/convert_texture.py --selftest
python tools/asset/convert_texture.py --probe <file.dds|file.raw1|file.w13td>
python tools/asset/convert_texture.py --meta <file> [--json]
python tools/asset/convert_texture.py --convert <in.dds|in.raw1> <out.dds> [--overwrite]
# subcommands retained: inspect|pack|unpack|sanitize
```

Exit codes: 0 ok, 1 corrupt/invalid, 2 usage, 3 unsupported format, 4 I/O/missing/overwrite, 5 unsafe path (inside repo / same as input).

## 3. Bounds / hardening

- Dimensions 1..4096; mip count <=16 and <= log2(max(w,h))+1.
- Declared payload computed per mip; truncated payload rejected; trailing bytes reported (sanitize/convert can trim).
- Input read cap (128 MiB) + DDS cap (64 MiB); container count cap (256); name length/ASCII sanitization for container entries.
- Output guard: refuses repo-internal destination and refuses overwriting input path; uses atomic temp+replace.
- No per-run handles leaked (context-managed reads/writes); synthetic selftest cleans its temp dir.

## 4. Validation (exact commands / exits)

- `python -m py_compile tools/asset/convert_texture.py` → `PY_COMPILE_OK`, exit 0.
- `python tools/asset/convert_texture.py --selftest` → `SELFTEST OK (53 checks passed)`, exit 0. (synthetic in-memory/temp fixtures only; includes DXT1/DXT3/DXT5, A8R8G8B8, A8L8, DX1 alias, RAW1 adapter, convert/probe/meta CLI, 4096-dim cap, overwrite/path-safety guards.)
- `python tools/asset/convert_texture.py --help` → exit 0 (shows --probe/--meta/--convert/--selftest).
- Smoke (synthetic temp DDS/RAW1/A8L8): `--probe` DXT1 exit 0; `--meta --json` exit 0; `--probe` RAW1 exit 0; `--convert` RAW1->DDS exit 0 (`raw1->dds(A8R8G8B8)`); `--probe` A8L8 exit 0; `--convert` A8L8 exit 0 (`normalized A8L8`).

## 5. Gaps / next

- Real MCLA texture dictionary conversion (.xtd/.xtl/RSC5/CTX1/swizzle) remains **[OPEN]** and blocked on BYO-local copy + format proof (see W08/W03).
- DXT recompression/quality tuning not implemented (by design; normalize/descriptor path only).
- Mesh/DFF/COL/TXD build from MCLA assets is not implemented and remains gated by W03/W13 spike decision. 
