# Deep Build Status Verification

Date: 2026-12-25 (UTC) · Workspace: `C:\Dev\shaisse_hub\skygfx_plus`

## Verdict: GREEN (incremental, up to date)

`python tools/fast_build.py --check` reports:

- Change Detection: **Sources unchanged, Shaders unchanged** → build skipped (0.04s)
- Deploy: **ASI already deployed (2,951,680 bytes - post-build)** (0.13s)
- Total 0.17s, exit 0.

## Artifact

| Item | Value |
|------|-------|
| Deployed ASI | `E:/games/gtasa_skygfx_plus/skygfx.asi` |
| Size | 2,951,680 bytes (matches fast_build expectation) |
| Mtime | 2026-12-24 16:45:24 UTC |
| Source files newer than ASI | **0** (checked `src/`, `shaders/`, `resources/`) |
| `build/Release/` | absent (no staged `skygfx.dll`; only `build/obj`, `build/shader_fc`, `build/*.vcxproj*`) |

Because no source, shader, or resource file is newer than the ASI, the
deployed binary corresponds to the current tree.

## Compiler diagnostics

`fast_build.py --check` does **not** invoke MSBuild, so it emits no compiler
output of its own.

The only persisted MSBuild log is `build/wp_build2.log` (dated **2026-12-23 18:12**,
20 `ERROR:` lines) — **stale forensics, not current state**. Two failure sites
were present in it:

- `src/render/pipeline_lights.cpp` — missing `pipeLightsReceiptTick`,
  `pipeLightNonFinite`, `pipeLightSanitizeColor`, `pipeLightSanitizeDir`,
  `s_plFixedTotal`, `s_plWndN`, `s_plWndNaN`, `s_plWndZero`, `s_plWndHaveCol`,
  `s_plLastCol`
- `src/render/bld_shadow.cpp:177` — `GetTexture` arg-2 conversion
  (`IDirect3DTexture9**` vs `IDirect3DBaseTexture9**`)

Both files were edited after that log was written
(`pipeline_lights.cpp` mtime 2026-12-24 07:38, `bld_shadow.cpp` 2026-12-23 18:18):
`bld_shadow.cpp` now has the explanatory comment + corrected pointer handling at
the `GetTexture` site, and `pipeline_lights.cpp` now references the receipt/sanitize
symbols that were missing. The successful Dec 24 build that produced the ASI
supersedes these errors.

`premake_log.txt` (2026-12-14) contains no errors/warnings.

## Git status (informational — 466 entries)

| Status | Count |
|--------|-------|
| Modified `M` | 154 |
| Deleted `D`  | 45 |
| Untracked `??` | 267 |

Notable: the working tree is heavily dirty (docs, CSOs, vcxproj, deleted legacy
`*_ps20.cso`, deleted `external/microsoft.dxsdk.d3dx.../LICENSE.txt`). None of
this blocks the incremental build, but a fresh full build (`--rebuild`) has not
been verified in this check.

## How to re-verify from scratch

```bash
python tools/fast_build.py --fastest --launch   # full build + deploy
python tools/fast_build.py --check              # expect GREEN
```

## Status

- Build green for the current tree via incremental check.
- Stale compiler errors in `build/wp_build2.log` are resolved in-source.
- No compile errors/warnings are observable without a fresh MSBuild run.
