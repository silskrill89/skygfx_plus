# Q59 - fast_build.py CSO output collision

Date: 2026-12-24 (UTC)
Lane: Q59, build tool. Scope: `tools/fast_build.py` + this report only.

## Finding (provable)

`get_shader_list()` produced two parallel FXC jobs targeting the same output files:

| output CSO | job A (single-entry) | job B (multi-entry) |
|---|---|---|
| `resources/cso/neoVehiclePass1VS.cso` | `shaders/vs/neoVehiclePass1VS.hlsl` `[main]` | `shaders/vehiclePipeVS.hlsl` `[main_neoPass1]` |
| `resources/cso/neoVehiclePass2VS.cso` | `shaders/vs/neoVehiclePass2VS.hlsl` `[main]` | `shaders/vehiclePipeVS.hlsl` `[main_neoPass2]` |

Both basenames are embedded via `resources/resource.rc:99-100`
(`IDR_NEOVEHICLEONEVS` 245, `IDR_NEOVEHICLETWOVS` 246,
`resources/resource.h:77-78`). Both rows were present before the fix, so the
pool could race and the embedded shader depended on completion order. Counts
before: 113 entries, 111 unique CSO basenames, 2 duplicates.
`shader_variants.cpp:111-112` names the consumer as
`vehiclePipeVS` `[main_neoPass1/2]`, and the existing checked-in CSOs already
match the multi-entry compile byte-for-byte (md5):
`neoVehiclePass1VS.cso` e9df2427a59c39765a417425708f3706 / 1724 bytes,
`neoVehiclePass2VS.cso` c8c342cd7da1a5abdd91aac8eb52c5be / 1312 bytes;
the single-entry sources compile to different bytes (1648 / 1188 bytes).

## Resolution

In `tools/fast_build.py`:
- `multi_entry` table moved above the single-entry scan; its output basenames
  form `reserved_cso` (duplicate rows inside the table raise `RuntimeError`).
- A single-entry `.hlsl` whose `stem.cso` is reserved by multi-entry is skipped
  with a `NOTE:` line (`vs/neoVehiclePass1VS.hlsl`, `vs/neoVehiclePass2VS.hlsl`).
  Multi-entry wins; no CSO names, Resource IDs or compiled outputs changed.
- `get_shader_list(include_colliding=True)` is used by `--check-shaders` so
  validation still covers all 113 source entry points (temp files only).
- `compile_shaders_parallel()` has a hard duplicate-output guard
  (`RuntimeError` on any repeated CSO basename) and prints the full
  "Output set: N unique CSO(s)" list every compile.

Cleanup review: validation temp files (`tempfile.mkstemp`) are removed in
`finally`; `subprocess.run` calls close pipes/handles; `Pool` uses a context
manager; no duplicate build outputs remain. (Existing CSO cleanup of
non-embedded files untouched; out of scope.)

## Validation

- `python -m py_compile tools/fast_build.py` -> exit 0.
- `python tools/fast_build.py --check-shaders` -> exit 0; **113 passed, 0 failed**.
- `python tools/fast_build.py --shaders` -> exit 0; 96 unique CSO outputs
  printed, 0 duplicate, 0 compiled / 96 up-to-date / 0 failed.
- ASI not rebuilt in this lane (shader-only validation requested); existing
  `E:\games\gtasa_skygfx_plus\skygfx.asi` = 2,889,728 bytes
  (mtime 2026-12-24 06:54:35 UTC).

Fix type: build-tool | Duration: 2026-12-24T06:57Z-2026-12-24T06:58Z | Files: tools/fast_build.py, docs/reports/q59-cso-collision.md
