#!/usr/bin/env python3
"""
SkyGFX Plus - Optimized Build Script
Parallel shader compilation, cached environment, tiered build modes.

Usage:
  python tools/fast_build.py              # Smart incremental: rebuild only if sources changed
  python tools/fast_build.py --fastest    # Always rebuild: skip all detection, just build+deploy
  python tools/fast_build.py --fast       # Smart: detect changes, skip if nothing modified
  python tools/fast_build.py --rebuild    # Clean + full rebuild + deploy
  python tools/fast_build.py --shaders    # Only compile shaders
  python tools/fast_build.py --deploy     # Only deploy existing DLL
  python tools/fast_build.py --launch     # Build + launch game
  python tools/fast_build.py --watch      # Auto-rebuild on file changes
  python tools/fast_build.py --clean      # Clean build (delete outputs, full rebuild)
  python tools/fast_build.py --reset-env  # Invalidate VS env cache and re-cache
  python tools/fast_build.py --open       # Open game directory after deploy
  python tools/fast_build.py --no-deploy  # Build without deploying
  python tools/fast_build.py --check-shaders  # Validate all shaders without building DLL
  python tools/fast_build.py --check      # Build: abort before MSBuild if any shader fails validate

Build Tiers:
  --fastest  : No detection. Compile shaders + MSBuild incremental + deploy. Fastest iteration.
  --fast     : Smart detection. Skip build if no source/shader changes since last build.
  (default)  : Same as --fastest (always build). MSBuild handles C++ incremental compilation.
  --rebuild  : Delete outputs, clean + rebuild from scratch, deploy.
  --clean    : Alias for --rebuild.

Validation:
  --check-shaders  : Run FXC validation on every HLSL entry point (parallel), print pass/fail
                     per shader, exit 1 if any fail. Never writes to resources/cso/.
  --check          : Before building the DLL, run --check-shaders first. Aborts the entire
                     build if any shader fails validation. Saves time by catching HLSL errors
                     early without waiting for MSBuild.
"""

import os
import re
import sys
import time
import shutil
import subprocess
import hashlib
import json
from pathlib import Path
from multiprocessing import Pool, cpu_count
from datetime import datetime

# ============================================================
# Paths
# ============================================================

PROJECT_DIR = Path(__file__).resolve().parent.parent
BUILD_DIR = PROJECT_DIR / 'build'
GAME_DIR = Path(r'E:\games\gtasa_skygfx_plus')
SHADERS_DIR = PROJECT_DIR / 'shaders'
CSO_DIR = PROJECT_DIR / 'resources' / 'cso'
CACHE_DIR = PROJECT_DIR / '.cache'
CACHE_DIR.mkdir(exist_ok=True)

# ============================================================
# SDK paths (static - no auto-detect overhead)
# ============================================================

FXC = r'C:\Program Files (x86)\Microsoft DirectX SDK (June 2010)\Utilities\bin\x86\fxc.exe'
MSBUILD = r'C:\Program Files\Microsoft Visual Studio\2022\Enterprise\MSBuild\Current\Bin\MSBuild.exe'
VCVARSALL = r'C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvarsall.bat'

# ============================================================
# Timing
# ============================================================

class Timer:
    def __init__(self):
        self.phases = {}
        self.current = None
        self.start = time.time()

    def begin(self, name):
        self.current = name
        self._t = time.time()
        print(f"\n--- {name} ---")

    def end(self):
        if self.current:
            elapsed = time.time() - self._t
            self.phases[self.current] = elapsed
            print(f"    ({elapsed:.2f}s)")

    def summary(self):
        total = time.time() - self.start
        print(f"\n{'='*50}")
        print(f"Build Summary ({total:.2f}s total):")
        for phase, t in self.phases.items():
            print(f"  {phase:20s} {t:6.2f}s")
        print(f"{'='*50}")

timer = Timer()

# ============================================================
# Game Process Management
# ============================================================

def kill_game_process():
    """Kill GTA SA process if running to avoid file-in-use errors."""
    try:
        result = subprocess.run(
            ['tasklist', '/FI', 'IMAGENAME eq gta_sa.exe', '/FO', 'CSV', '/NH'],
            capture_output=True, text=True, timeout=5
        )
        if 'gta_sa.exe' in result.stdout.lower():
            subprocess.run(['taskkill', '/F', '/IM', 'gta_sa.exe'],
                         capture_output=True, timeout=5)
            print("  Killed running gta_sa.exe")
            time.sleep(0.5)
    except Exception:
        pass

# ============================================================
# Source Change Detection
# ============================================================

def get_source_mtimes():
    """Get mtime+size fingerprint of all source files. Returns a dict of
    {relative_path: (mtime, size)} for deterministic hashing."""
    src_dir = PROJECT_DIR / 'src'
    if not src_dir.exists():
        return {}

    fingerprint = {}
    for ext in ['*.cpp', '*.h', '*.hpp']:
        for f in src_dir.rglob(ext):
            rel = f.relative_to(PROJECT_DIR)
            stat = f.stat()
            fingerprint[str(rel)] = (stat.st_mtime, stat.st_size)
    return fingerprint

def get_shader_mtimes():
    """Get mtime fingerprint of all shader source files."""
    fingerprint = {}
    for subdir in ['ps', 'vs']:
        shader_dir = SHADERS_DIR / subdir
        if not shader_dir.exists():
            continue
        for f in shader_dir.rglob('*.hlsl'):
            rel = f.relative_to(PROJECT_DIR)
            stat = f.stat()
            fingerprint[str(rel)] = (stat.st_mtime, stat.st_size)
    # Also check root shaders dir
    for f in SHADERS_DIR.glob('*.hlsl'):
        rel = f.relative_to(PROJECT_DIR)
        stat = f.stat()
        fingerprint[str(rel)] = (stat.st_mtime, stat.st_size)
    # Shared includes: editing one must recompile every dependent shader.
    include_dir = SHADERS_DIR / 'include'
    if include_dir.exists():
        for ext in ('*.hlsl', '*.hlsli'):
            for f in include_dir.rglob(ext):
                rel = f.relative_to(PROJECT_DIR)
                stat = f.stat()
                fingerprint[str(rel)] = (stat.st_mtime, stat.st_size)
    return fingerprint

def compute_fingerprint(data):
    """Compute a deterministic hash from a fingerprint dict."""
    hasher = hashlib.md5()
    for key in sorted(data.keys()):
        mtime, size = data[key]
        hasher.update(f"{key}:{mtime}:{size}\n".encode())
    return hasher.hexdigest()

def check_changes():
    """Check what has changed since the last build. Returns:
    (sources_changed: bool, shaders_changed: bool, any_changed: bool)
    
    Does NOT auto-write the hash — only commit_hash() does that after
    a successful build.
    """
    cache_file = CACHE_DIR / 'build_fingerprint.json'

    src_fp = get_source_mtimes()
    shader_fp = get_shader_mtimes()

    current = {
        'sources': compute_fingerprint(src_fp) if src_fp else '',
        'shaders': compute_fingerprint(shader_fp) if shader_fp else '',
    }

    if not cache_file.exists():
        return True, True, True

    with open(cache_file, 'r') as f:
        saved = json.load(f)

    src_changed = current['sources'] != saved.get('sources', '')
    shd_changed = current['shaders'] != saved.get('shaders', '')
    return src_changed, shd_changed, src_changed or shd_changed

def commit_hash():
    """Write current fingerprint after a successful build. Only call
    when the build actually succeeded — prevents failed builds from
    'consuming' the change detection."""
    cache_file = CACHE_DIR / 'build_fingerprint.json'

    src_fp = get_source_mtimes()
    shader_fp = get_shader_mtimes()

    current = {
        'sources': compute_fingerprint(src_fp) if src_fp else '',
        'shaders': compute_fingerprint(shader_fp) if shader_fp else '',
    }

    with open(cache_file, 'w') as f:
        json.dump(current, f, indent=2)

def sources_changed():
    """Legacy interface: returns True if any sources changed."""
    _, _, any_changed = check_changes()
    return any_changed

# ============================================================
# VS Environment Cache
# ============================================================

def get_vs_env_cached(force_refresh=False):
    """Get VS environment, cached to disk for speed."""
    cache_file = CACHE_DIR / 'vs_env.json'

    if force_refresh and cache_file.exists():
        cache_file.unlink()
        print("  VS env cache invalidated")

    # Check if cache exists and is recent (1 hour)
    if cache_file.exists():
        age = time.time() - cache_file.stat().st_mtime
        if age < 3600:
            with open(cache_file, 'r') as f:
                return json.load(f)

    # Run vcvarsall.bat and cache result
    print("  Caching VS environment...")
    cmd = f'"{VCVARSALL}" x86 && set'
    result = subprocess.run(cmd, shell=True, capture_output=True, text=True)
    if result.returncode != 0:
        return None

    env = {}
    seen_keys = set()
    for line in result.stdout.splitlines():
        if '=' in line:
            key, _, value = line.partition('=')
            key_lower = key.lower()
            if key_lower in seen_keys:
                continue
            seen_keys.add(key_lower)
            env[key] = value

    with open(cache_file, 'w') as f:
        json.dump(env, f)
    return env

def reset_env_cache():
    """Delete VS env cache file."""
    cache_file = CACHE_DIR / 'vs_env.json'
    if cache_file.exists():
        cache_file.unlink()
        print("  VS env cache deleted")
    else:
        print("  VS env cache already empty")

# ============================================================
# Parallel Shader Compilation
# ============================================================

def _file_md5(path):
    """Compute MD5 hash of a file's content."""
    h = hashlib.md5()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(65536), b''):
            h.update(chunk)
    return h.hexdigest()

_INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.MULTILINE)

def _collect_shader_deps(hlsl_path):
    """Return every file the shader depends on: the entry file plus all
    transitive #include targets (resolved relative to the including file,
    then falling back to shaders/include/). Sorted for determinism."""
    seen = set()
    stack = [Path(hlsl_path)]
    while stack:
        p = stack.pop()
        try:
            rp = p.resolve()
        except OSError:
            continue
        if rp in seen or not p.is_file():
            continue
        seen.add(rp)
        try:
            text = p.read_text(errors='ignore')
        except OSError:
            continue
        for inc in _INCLUDE_RE.findall(text):
            cand = p.parent / inc
            if cand.is_file():
                stack.append(cand)
                continue
            alt = SHADERS_DIR / 'include' / Path(inc).name
            if alt.is_file():
                stack.append(alt)
    return sorted(seen)

def _shader_content_hash(hlsl_path):
    """Fingerprint of a shader entry point AND its transitive includes.

    Hashing only the entry .hlsl used to leave dependents stale after an
    edit to shaders/include/*.hlsl. Include the resolved path and content
    of every dependency so any include edit invalidates the cache."""
    h = hashlib.md5()
    for dep in _collect_shader_deps(hlsl_path):
        h.update(str(dep).encode())
        h.update(_file_md5(dep).encode())
    return h.hexdigest()

def _read_shader_hash_cache():
    """Load the shader content hash cache (md5 of HLSL source)."""
    cache_file = CACHE_DIR / 'shader_hashes.json'
    if cache_file.exists():
        try:
            with open(cache_file, 'r') as f:
                return json.load(f)
        except Exception:
            pass
    return {}

def _write_shader_hash_cache(cache):
    """Write shader content hash cache."""
    cache_file = CACHE_DIR / 'shader_hashes.json'
    with open(cache_file, 'w') as f:
        json.dump(cache, f, indent=2)

# Module-level cache (loaded once per process in Pool)
_shader_hash_cache = None

def compile_single_shader(args):
    """Compile a single shader. Called by multiprocessing Pool.
    
    Workers only READ the hash cache — the cache is updated once after
    all workers finish to avoid multiprocessing race conditions."""
    global _shader_hash_cache
    fxc, hlsl_path, cso_path, profile, entry = args

    # Load cache once per worker process
    if _shader_hash_cache is None:
        _shader_hash_cache = _read_shader_hash_cache()

    # Skip if HLSL content hasn't changed (content hash of entry + all
    # transitive #includes, not mtime)
    hlsl_hash = _shader_content_hash(hlsl_path)
    cache_key = f"{hlsl_path}:{entry}"
    if os.path.exists(cso_path) and cache_key in _shader_hash_cache:
        if _shader_hash_cache[cache_key] == hlsl_hash:
            return ('skip', hlsl_path, cache_key, hlsl_hash)

    result = subprocess.run(
        [fxc, '/T', profile, '/nologo', '/E', entry, '/Fo', cso_path, hlsl_path],
        capture_output=True, text=True
    )
    if result.returncode == 0:
        # FXC writes warnings to stderr even on success - keep them so the
        # caller can print a per-shader warning summary.
        warn_text = result.stderr.strip() if result.stderr else ''
        return ('ok', hlsl_path, cache_key, hlsl_hash, warn_text)
    else:
        # Full error text for diagnosis
        err_text = result.stderr.strip() if result.stderr else 'Unknown error'
        return ('fail', hlsl_path, None, err_text)

def validate_single_shader(args):
    """Validate a shader by compiling to a temp target. Never writes to CSO dir.
    Called by multiprocessing Pool. Returns (status, hlsl_path, entry, detail)."""
    fxc, hlsl_path, _cso_path, profile, entry = args
    name = Path(hlsl_path).name

    # Compile to a temp file in system temp directory, then delete it
    import tempfile
    fd, tmp_path = tempfile.mkstemp(suffix='.cso')
    os.close(fd)
    try:
        result = subprocess.run(
            [fxc, '/T', profile, '/nologo', '/E', entry, '/Fo', tmp_path, hlsl_path],
            capture_output=True, text=True
        )
        if result.returncode == 0:
            return ('ok', hlsl_path, entry, None)
        else:
            err_text = result.stderr.strip() if result.stderr else 'Unknown error'
            return ('fail', hlsl_path, entry, err_text)
    finally:
        try:
            os.remove(tmp_path)
        except Exception:
            pass

def get_shader_list(include_colliding=False):
    """Get list of all shaders to compile.

    Guarantees one job per output CSO for compile jobs. The multi_entry table
    below is the canonical owner of each consolidated CSO; a single-entry
    .hlsl whose stem resolves to the same CSO basename (e.g.
    vs/neoVehiclePass1VS.hlsl vs vehiclePipeVS.hlsl [main_neoPass1] ->
    neoVehiclePass1VS.cso) is skipped with a NOTE instead of racing a second
    FXC job onto the same file. include_colliding=True keeps those entries
    (used by --check-shaders so validation still covers every source file;
    validation writes only per-job temp files).
    """
    shaders = []

    # Multi-entry consolidated shaders
    multi_entry = [
        ('vs_3_0', 'vehiclePipeVS.hlsl', 'main_vehiclePBR', 'vehiclePBRVS.cso'),
        ('vs_3_0', 'vehiclePipeVS.hlsl', 'main_ps2CarFx', 'ps2CarFxVS.cso'),
        ('vs_3_0', 'vehiclePipeVS.hlsl', 'main_specCarFx', 'specCarFxVS.cso'),
        ('vs_3_0', 'vehiclePipeVS.hlsl', 'main_xboxCar', 'xboxCarVS.cso'),
        ('vs_3_0', 'vehiclePipeVS.hlsl', 'main_leedsCarFx', 'leedsCarFxVS.cso'),
        ('vs_3_0', 'vehiclePipeVS.hlsl', 'main_mobileVehicle', 'mobileVehicleVS.cso'),
        ('vs_3_0', 'vehiclePipeVS.hlsl', 'main_neoPass1', 'neoVehiclePass1VS.cso'),
        ('vs_3_0', 'vehiclePipeVS.hlsl', 'main_neoPass2', 'neoVehiclePass2VS.cso'),
        # VehiclePBR_Modern.hlsl — the 6 VEHICLE entry points from one file.
        # main_building is NOT here: the building PBR entry was split into its
        # own translation unit (shaders/ps/BuildingPBRPS.hlsl, row below) so
        # the building pipeline shares only include files with the vehicle one
        # (docs/reports/universal-specular.md "Building/vehicle separation").
        ('ps_3_0', 'VehiclePBR_Modern.hlsl', 'main', 'VehiclePBR_Modern.cso'),
        ('ps_3_0', 'VehiclePBR_Modern.hlsl', 'main_normMapVehicle', 'normMapVehiclePS.cso'),
        ('ps_3_0', 'VehiclePBR_Modern.hlsl', 'main_mobileVehicle', 'mobileVehiclePS.cso'),
        ('ps_3_0', 'VehiclePBR_Modern.hlsl', 'main_specCarFx', 'specCarFxPS.cso'),
        ('ps_3_0', 'VehiclePBR_Modern.hlsl', 'main_rubber', 'Rubber_Vehicle_Modern.cso'),
        ('ps_3_0', 'VehiclePBR_Modern.hlsl', 'main_ps2EnvSpecFx', 'ps2EnvSpecFxPS.cso'),
        # BuildingPBRPS.hlsl — building PBR entry (own TU). Output CSO name and
        # IDR_BUILDINGPBRPS (239) are contracts and stay unchanged.
        ('ps_3_0', 'BuildingPBRPS.hlsl', 'main_building', 'BuildingPBRPS.cso'),
        # buildingPipePS.hlsl (shaders/ root) — terrain splat PS. Consumed ONLY
        # by the PBR building callback under buildingPBRVS (the one building VS
        # exporting world normal/pos in TEXCOORD1/2). IDR_TERRAINSPLATPS.
        ('ps_3_0', 'buildingPipePS.hlsl', 'main_terrainSplat', 'terrainSplatPS.cso'),
        # Water_Parallax.hlsl — water style entries (waterStyle INI selector)
        ('ps_3_0', 'Water_Parallax.hlsl', 'main_xbox', 'Water_Parallax.cso'),
        ('ps_3_0', 'Water_Parallax.hlsl', 'main_iv', 'Water_IV.cso'),
        ('ps_3_0', 'Water_Parallax.hlsl', 'main_v', 'Water_V.cso'),
        # main_gta5: consumed by waterPipe.cpp (waterStyle=3, IDR_WATER_GTA5
        # 247 -> cso/Water_GTA5.cso). Was missing here, so the CSO was never
        # built and the style silently fell back to the V entry.
        ('ps_3_0', 'Water_Parallax.hlsl', 'main_gta5', 'Water_GTA5.cso'),
        # NOT listed on purpose: shaders/ps/gta5/VehiclePBR_GTA5.hlsl [main].
        # It has no IDR and no consumer in src/ (gta5_mode.cpp is a stub), so
        # compiling it would only produce an unembeddable CSO.
        # PipeChain.hlsl — per-pass entries (legacy union `main` still compiled
        # by the single-entry rule into PipeChain.cso)
        ('ps_3_0', 'PipeChain.hlsl', 'main_input', 'PipeChain_Input.cso'),
        ('ps_3_0', 'PipeChain.hlsl', 'main_mid_a', 'PipeChain_MidA.cso'),
        ('ps_3_0', 'PipeChain.hlsl', 'main_mid_b', 'PipeChain_MidB.cso'),
        ('ps_3_0', 'PipeChain.hlsl', 'main_output', 'PipeChain_Output.cso'),
        ('ps_3_0', 'PipeChain.hlsl', 'main_classify', 'PipeChain_Classify.cso'),
        # BloomPyramid.hlsl — bloom pyramid entries (postfx.cpp DrawBloom,
        # IDR_BLOOM_EXTRACT 270 / DOWNSAMPLE 271 / UPSAMPLE 272 / COMPOSITE 273)
        ('ps_3_0', 'BloomPyramid.hlsl', 'main_extract', 'Bloom_Extract.cso'),
        ('ps_3_0', 'BloomPyramid.hlsl', 'main_downsample', 'Bloom_Downsample.cso'),
        ('ps_3_0', 'BloomPyramid.hlsl', 'main_upsample', 'Bloom_Upsample.cso'),
        ('ps_3_0', 'BloomPyramid.hlsl', 'main_composite', 'Bloom_Composite.cso'),
        # DOFChain.hlsl — depth-of-field entries (postfx.cpp DrawDOF,
        # IDR_DOF_COC 265 / BOKEH 266 / TENT 267 / COMBINE 268)
        ('ps_3_0', 'DOFChain.hlsl', 'main_coc', 'DOF_CoC.cso'),
        ('ps_3_0', 'DOFChain.hlsl', 'main_bokeh', 'DOF_Bokeh.cso'),
        ('ps_3_0', 'DOFChain.hlsl', 'main_tent', 'DOF_Tent.cso'),
        ('ps_3_0', 'DOFChain.hlsl', 'main_combine', 'DOF_Combine.cso'),
    ]

    # Basenames claimed by multi-entry jobs (also guards duplicate rows in
    # the table itself). Multi-entry wins over single-entry stems.
    reserved_cso = {}
    for profile, src_file, entry, out_cso in multi_entry:
        key = out_cso.lower()
        if key in reserved_cso:
            raise RuntimeError(
                f"fast_build.py: duplicate multi_entry output {out_cso} "
                f"({src_file} [{entry}] vs {reserved_cso[key][0]} [{reserved_cso[key][1]}])")
        reserved_cso[key] = (src_file, entry)

    # Single-entry shaders
    for subdir, profile in [('ps', 'ps_3_0'), ('vs', 'vs_3_0')]:
        shader_dir = SHADERS_DIR / subdir
        if not shader_dir.exists():
            continue
        # Collect all HLSL stems at root level to detect subdir collisions
        root_stems = set()
        for f in shader_dir.glob('*.hlsl'):
            root_stems.add(f.stem)
        for f in shader_dir.rglob('*.hlsl'):
            # GTAIV VS CSOs are prebuilt binaries with no source; compiling a
            # same-named .hlsl would silently replace them. GTAIVBuilding_vs is
            # the ONE exception: it now has an audited source (shaders/vs/
            # GTAIVBuilding_vs.hlsl) that matches what the building callback
            # uploads, so it must be rebuilt into resources/cso/.
            if 'GTAIV' in f.name and subdir == 'vs' and f.name != 'GTAIVBuilding_vs.hlsl':
                continue
            # Skip files handled by multi_entry (dedicated entry points)
            # BuildingPBRPS.hlsl is a multi_entry source whose only entry is
            # main_building (no `main`), so it must not get a single-entry job.
            if f.name in ('VehiclePBR_Modern.hlsl', 'BuildingPBRPS.hlsl',
                           'normMapVehiclePS.hlsl',
                           'mobileVehiclePS.hlsl', 'mobileVehicleVS.hlsl',
                           'Water_Parallax.hlsl', 'BloomPyramid.hlsl',
                           'DOFChain.hlsl'):
                continue
            # Skip subdirectory files whose stem collides with a root file
            # (root file takes priority; multi_entry handles redirects)
            if f.parent != shader_dir and f.stem in root_stems:
                print(f"  NOTE: {f.relative_to(PROJECT_DIR)} skipped - stem "
                      f"'{f.stem}' collides with {subdir}/{f.stem}.hlsl (root wins)")
                continue
            cso_name = f.stem + '.cso'
            if cso_name.lower() in reserved_cso:
                owner_src, owner_entry = reserved_cso[cso_name.lower()]
                if not include_colliding:
                    print(f"  NOTE: {f.relative_to(PROJECT_DIR)} skipped - output "
                          f"{cso_name} is owned by multi_entry {owner_src} [{owner_entry}]")
                    continue
            cso_path = CSO_DIR / cso_name
            shaders.append((FXC, str(f), str(cso_path), profile, 'main'))

    for profile, src_file, entry, out_cso in multi_entry:
        hlsl_path = SHADERS_DIR / src_file
        if not hlsl_path.exists():
            hlsl_path = SHADERS_DIR / 'ps' / src_file
            if not hlsl_path.exists():
                hlsl_path = SHADERS_DIR / 'vs' / src_file
        if hlsl_path.exists():
            cso_path = CSO_DIR / out_cso
            shaders.append((FXC, str(hlsl_path), str(cso_path), profile, entry))

    return shaders

def _embedded_cso_names():
    """Basenames (lowercase) of every CSO embedded via resources/Resource.rc.

    A compiled CSO with no IDR entry can never be loaded at runtime (all
    shader loads go through makePS/makeVS with an IDR id), so compiling it
    every build is pure waste. Parsed from the .rc so the skip-list stays
    in sync with what is actually embedded."""
    rc_file = PROJECT_DIR / 'resources' / 'Resource.rc'
    if not rc_file.exists():
        rc_file = PROJECT_DIR / 'resources' / 'resource.rc'
    names = set()
    try:
        text = rc_file.read_text(errors='ignore')
    except OSError:
        return names
    # Strip comments first: a parked row (`// IDR_X RCDATA "cso/X.cso"`) must
    # NOT count as embedded, or its CSO keeps being compiled every build.
    text = re.sub(r'//[^\n]*', '', text)
    for m in re.finditer(r'RCDATA\s+"cso/([^"]+)"', text):
        names.add(m.group(1).lower())
    return names

def compile_shaders_parallel():
    """Compile all shaders in parallel using multiprocessing."""
    timer.begin("Shader Compilation")

    CSO_DIR.mkdir(exist_ok=True)
    shaders = get_shader_list()

    # Skip sources whose CSO is never embedded (no IDR entry) - they are
    # dead weight compiled on every build. Validation (--check-shaders)
    # still covers the full list below.
    embedded = _embedded_cso_names()
    if embedded:
        skipped = [s for s in shaders if Path(s[2]).name.lower() not in embedded]
        if skipped:
            names = sorted({Path(s[1]).name for s in skipped})
            print(f"  Skipping {len(skipped)} shader(s) with no IDR entry in Resource.rc: "
                  f"{', '.join(names)}")
        shaders = [s for s in shaders if Path(s[2]).name.lower() in embedded]

    # Hard guard: two parallel FXC jobs must never race onto one CSO.
    seen_outputs = {}
    for s in shaders:
        out_key = Path(s[2]).name.lower()
        if out_key in seen_outputs:
            raise RuntimeError(
                f"fast_build.py: duplicate CSO output {Path(s[2]).name}: "
                f"{seen_outputs[out_key]} vs {s[1]} [{s[4]}]")
        seen_outputs[out_key] = (s[1], s[4])
    out_names = sorted(Path(s[2]).name for s in shaders)
    print(f"  Output set: {len(out_names)} unique CSO(s):")
    for i in range(0, len(out_names), 12):
        print(f"    {', '.join(out_names[i:i+12])}")

    if not shaders:
        print("  No shaders found")
        timer.end()
        return True

    num_workers = min(cpu_count(), len(shaders))
    print(f"  Compiling {len(shaders)} shaders with {num_workers} workers...")

    results = {'ok': 0, 'skip': 0, 'fail': 0}
    failures = []
    warnings = []
    updated_cache = _read_shader_hash_cache()

    with Pool(num_workers) as pool:
        for result in pool.imap_unordered(compile_single_shader, shaders):
            status = result[0]
            name = Path(result[1]).name
            if status == 'ok':
                results['ok'] += 1
                # Collect hash updates from successful compiles
                cache_key = result[2]
                hlsl_hash = result[3]
                updated_cache[cache_key] = hlsl_hash
                warn_text = result[4] if len(result) > 4 else ''
                if warn_text:
                    warnings.append((name, warn_text))
                print(f"  OK:   {name}")
            elif status == 'skip':
                results['skip'] += 1
            elif status == 'fail':
                results['fail'] += 1
                err = result[3] if len(result) > 3 else 'Unknown error'
                failures.append((name, err))
                print(f"  FAIL: {name} - {err.split(chr(10))[0] if chr(10) in err else err}")
                # Print full error block indented
                for line in err.split('\n'):
                    print(f"    {line}")

    # Write updated cache once after all workers finish
    _write_shader_hash_cache(updated_cache)

    print(f"  {results['ok']} compiled, {results['skip']} up-to-date, {results['fail']} failed")
    if warnings:
        print(f"\n  FXC warnings ({len(warnings)} shader(s) compiled with warnings):")
        for name, warn_text in warnings:
            print(f"    {name}:")
            for line in warn_text.split('\n'):
                if line.strip():
                    print(f"      {line.strip()}")
    if results['fail'] > 0:
        print(f"\n  *** {results['fail']} shader(s) FAILED — see errors above ***")
    timer.end()
    return results['fail'] == 0

def validate_shaders_parallel():
    """Validate all shaders via FXC compilation to temp files (no CSO writes).
    Returns True if all pass, False if any fail. Parallel workers."""
    timer.begin("Shader Validation")

    shaders = get_shader_list(include_colliding=True)

    if not shaders:
        print("  No shaders found to validate")
        timer.end()
        return True

    num_workers = min(cpu_count(), len(shaders))
    print(f"  Validating {len(shaders)} shader entry points with {num_workers} workers...")

    results = {'ok': 0, 'fail': 0}
    failures = []

    with Pool(num_workers) as pool:
        for result in pool.imap_unordered(validate_single_shader, shaders):
            status = result[0]
            name = Path(result[1]).name
            entry = result[2]
            if status == 'ok':
                results['ok'] += 1
                if entry and entry != 'main':
                    print(f"  PASS: {name} [{entry}]")
                else:
                    print(f"  PASS: {name}")
            elif status == 'fail':
                results['fail'] += 1
                err = result[3] if len(result) > 3 else 'Unknown error'
                failures.append((name, entry, err))
                if entry and entry != 'main':
                    print(f"  FAIL: {name} [{entry}]")
                else:
                    print(f"  FAIL: {name}")
                # Print full FXC error block indented for readability
                for line in err.split('\n'):
                    print(f"    {line}")

    print(f"  {results['ok']} passed, {results['fail']} failed")
    timer.end()
    return results['fail'] == 0

# ============================================================
# Build
# ============================================================

def normalize_env(env):
    """Normalize environment variables to avoid case-insensitive duplicates.
    
    Windows env blocks are case-insensitive but Python dicts are case-sensitive.
    This can cause MSBuild/CL.exe to see duplicate keys like PROGRAMW6432 and
    ProgramW6432. We build a case-insensitive dedup dict and return it.
    """
    normalized = {}
    seen = set()
    for key, value in env.items():
        key_lower = key.lower()
        if key_lower in seen:
            continue
        seen.add(key_lower)
        normalized[key] = value
    return normalized

def build(clean=False):
    """Build project via MSBuild using VS env (no os.environ merge to avoid case collisions)."""
    timer.begin("MSBuild")

    # Kill game if running — the ASI may be locked
    kill_game_process()

    proj = BUILD_DIR / 'skygfx.vcxproj'
    if not proj.exists():
        print(f"  FAIL: {proj} not found")
        timer.end()
        return False

    vs_env = get_vs_env_cached()
    # Only use VS env — do NOT merge os.environ (Git Bash has PROGRAMW6432,
    # VS has ProgramW6432, case-different keys break CL.exe MSB6001).
    build_env = vs_env if vs_env else os.environ.copy()
    build_env = normalize_env(build_env)

    if clean:
        print("  Clean build - removing all outputs")
        for out_dir in [BUILD_DIR / 'obj' / 'Release', BUILD_DIR / 'bin',
                        PROJECT_DIR / 'bin' / 'Release']:
            if out_dir.exists():
                shutil.rmtree(out_dir, ignore_errors=True)
                print(f"    Removed: {out_dir}")

        cmd = [MSBUILD, str(proj), '/p:Configuration=Release', '/p:Platform=Win32',
               '/t:Clean;Rebuild', '/nologo', '/v:minimal', '/m']
        print(f"  MSBuild Release|Win32 (clean+rebuild)")
    else:
        cmd = [MSBUILD, str(proj), '/p:Configuration=Release', '/p:Platform=Win32',
               '/nologo', '/v:minimal', '/m']
        print(f"  MSBuild Release|Win32 (incremental)")

    result = subprocess.run(cmd, capture_output=True, text=True,
                           cwd=str(PROJECT_DIR), env=build_env)

    # Check for compile/link errors (ignore post-build copy failures —
    # the DLL was already produced, deploy() handles the copy)
    has_error = False
    for line in result.stdout.split('\n'):
        s = line.strip()
        # Ignore MSB3073 (post-build event) and copy errors — DLL was built
        if 'error ' in s.lower() and 'MSB3073' not in s and 'copy ' not in s.lower():
            print(f"  ERROR: {s}")
            has_error = True

    if has_error:
        print("  Last output lines:")
        for l in result.stdout.split('\n')[-10:]:
            if l.strip():
                print(f"    {l.strip()}")
        timer.end()
        return False

    # Check output — post-build copies DLL→ASI then deletes DLL,
    # so check for ASI (primary) then DLL (before post-build runs)
    asi_path = GAME_DIR / 'skygfx.asi'
    dll_path = GAME_DIR / 'skygfx.dll'
    alt_dll = PROJECT_DIR / 'bin' / 'Release' / 'skygfx.dll'

    for p in [asi_path, dll_path, alt_dll]:
        if p.exists():
            print(f"  Output: {p} ({p.stat().st_size:,} bytes)")
            timer.end()
            return True

    print("  WARNING: Output file not found (DLL or ASI)")
    timer.end()
    return False

# ============================================================
# Deploy
# ============================================================

def deploy(force=False):
    """Copy ASI + INI to game directory. If force=True, skip backups and just replace."""
    timer.begin("Deploy")

    kill_game_process()

    # Find DLL — post-build copies DLL directly to game dir as .asi
    dll_src = None
    asi_dst = GAME_DIR / 'skygfx.asi'
    for p in [PROJECT_DIR / 'build' / 'Release' / 'skygfx.dll',
              PROJECT_DIR / 'bin' / 'Release' / 'skygfx.dll',
              GAME_DIR / 'skygfx.dll']:
        if p.exists():
            dll_src = p
            break

    # If post-build already placed the ASI in game dir, consider it deployed
    if not dll_src and asi_dst.exists():
        print(f"  ASI already deployed ({asi_dst.stat().st_size:,} bytes - post-build)")
        timer.end()
        return

    asi_dst = GAME_DIR / 'skygfx.asi'

    if dll_src:
        if force:
            shutil.copy2(dll_src, asi_dst)
            print(f"  ASI deployed ({asi_dst.stat().st_size:,} bytes - FORCE REPLACED)")
        else:
            if asi_dst.exists():
                backup_dir = PROJECT_DIR / 'backups'
                backup_dir.mkdir(exist_ok=True)
                ts = datetime.now().strftime('%Y%m%d_%H%M%S')
                shutil.copy2(asi_dst, backup_dir / f'skygfx_{ts}.asi')

            for old in [asi_dst, asi_dst.with_suffix('.disabled'),
                        Path(str(asi_dst) + '.dl_l')]:
                if old.exists():
                    old.unlink()

            shutil.copy2(dll_src, asi_dst)
            print(f"  ASI deployed ({asi_dst.stat().st_size:,} bytes)")
    else:
        print("  No DLL found to deploy")

    ini_dst = GAME_DIR / 'skygfx.ini'
    if not ini_dst.exists():
        ini_src = PROJECT_DIR / 'bin' / 'Release' / 'skygfx.ini'
        if ini_src.exists():
            shutil.copy2(ini_src, ini_dst)
            print(f"  INI deployed (new)")
    else:
        print(f"  INI preserved (exists)")

    timer.end()

# ============================================================
# Launch
# ============================================================

def launch_game():
    """Launch GTA SA."""
    timer.begin("Launch")
    exe = GAME_DIR / 'gta_sa.exe'
    if exe.exists():
        print(f"  Launching {exe}")
        subprocess.Popen([str(exe)], cwd=str(GAME_DIR))
    else:
        print(f"  FAIL: {exe} not found")
    timer.end()

# ============================================================
# Watch Mode
# ============================================================

def watch_mode():
    """Watch for file changes and auto-rebuild."""
    import time
    try:
        from watchdog.observers import Observer
        from watchdog.events import FileSystemEventHandler
    except ImportError:
        print("  watch mode requires: pip install watchdog")
        return

    print("Watch mode - monitoring for changes...")
    print("Press Ctrl+C to stop")

    class ShaderHandler(FileSystemEventHandler):
        def on_modified(self, event):
            if event.src_path.endswith('.hlsl'):
                print(f"\n[CHANGE] {event.src_path}")
                compile_shaders_parallel()

    class SourceHandler(FileSystemEventHandler):
        def on_modified(self, event):
            if event.src_path.endswith(('.cpp', '.h')):
                print(f"\n[CHANGE] {event.src_path}")
                if build():
                    deploy()

    observer = Observer()
    observer.schedule(ShaderHandler(), str(SHADERS_DIR), recursive=True)
    observer.schedule(SourceHandler(), str(PROJECT_DIR / 'src'), recursive=True)
    observer.start()

    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        observer.stop()
        print("\nWatch stopped")
    observer.join()

# ============================================================
# Main
# ============================================================

def main():
    args = sys.argv[1:]
    known = {
        '--fastest', '--fast', '--rebuild', '--clean', '--shaders', '--deploy',
        '--launch', '--watch', '--force', '--reset-env', '--open',
        '--no-deploy', '--check-shaders', '--check', '--help', '-h',
    }
    # Never build on a mistyped/unknown flag (a bare `--help` used to run a
    # full build and deploy over the live ASI).
    if '--help' in args or '-h' in args:
        print(__doc__)
        return
    unknown = [a for a in args if a not in known]
    if unknown:
        print(f"Unknown argument(s): {' '.join(unknown)}")
        print(__doc__)
        sys.exit(2)
    fastest = '--fastest' in args
    fast = '--fast' in args
    rebuild = '--rebuild' in args or '--clean' in args
    shaders_only = '--shaders' in args
    deploy_only = '--deploy' in args
    launch = '--launch' in args
    watch = '--watch' in args
    force = '--force' in args
    reset_env = '--reset-env' in args
    open_dir = '--open' in args
    no_deploy = '--no-deploy' in args
    check_shaders = '--check-shaders' in args
    check_before_build = '--check' in args

    print("=" * 50)
    print("  SkyGFX Plus - Fast Build")
    print("=" * 50)

    if reset_env:
        reset_env_cache()
        if not any([fastest, fast, rebuild, shaders_only, deploy_only, watch, check_shaders]):
            timer.summary()
            return

    # Check-shaders-only mode: validate all shaders without building
    if check_shaders:
        ok = validate_shaders_parallel()
        timer.summary()
        if not ok:
            print("\n  SHADER VALIDATION FAILED")
            sys.exit(1)
        print("\n  All shaders valid")
        return

    # Deploy-only mode
    if deploy_only:
        deploy(force=force)
        if launch:
            launch_game()
        if open_dir:
            subprocess.Popen(['explorer', str(GAME_DIR)])
        timer.summary()
        return

    # Shaders-only mode
    if shaders_only:
        compile_shaders_parallel()
        timer.summary()
        return

    # Watch mode
    if watch:
        compile_shaders_parallel()
        if build():
            if not no_deploy:
                deploy(force=force)
        watch_mode()
        return

    # --- Build tier selection ---
    #
    # --fastest : Always build. No change detection. Shaders + MSBuild + deploy.
    # --fast    : Smart detection. Skip build if sources AND shaders unchanged.
    # (default) : Same as --fastest (always build). MSBuild handles C++ incremental.
    # --rebuild : Delete outputs, clean + rebuild from scratch.

    do_build = True
    do_clean = rebuild

    if not fastest and not rebuild:
        # Smart mode: check if anything actually changed
        timer.begin("Change Detection")
        src_changed, shd_changed, any_changed = check_changes()

        if not any_changed:
            print(f"  Sources: unchanged, Shaders: unchanged")
            print("  Nothing changed since last build - skipping build")
            do_build = False
        else:
            src_tag = "CHANGED" if src_changed else "ok"
            shd_tag = "CHANGED" if shd_changed else "ok"
            print(f"  Sources: {src_tag}, Shaders: {shd_tag}")
        timer.end()

    if do_build:
        # Pre-build shader validation gate (--check): catch HLSL syntax errors early.
        # When --check is on, validate before actual compilation so we fail fast.
        # Also auto-validate when the shader set changed (nearly free — same FXC call).
        do_validate = check_before_build
        if not check_before_build and not fastest and not rebuild:
            # In smart mode, validate if shaders changed (the real compile would hit them anyway)
            try:
                _, shd_changed, _ = check_changes()
                do_validate = shd_changed
            except Exception:
                pass

        if do_validate:
            print("  PRE-BUILD SHADER VALIDATION:")
            if not validate_shaders_parallel():
                print("\n  SHADER VALIDATION FAILED — fix HLSL errors above before building")
                sys.exit(1)
            print("  Shader validation passed, proceeding to build")

        # Compile shaders
        if not compile_shaders_parallel():
            print("\n  SHADER COMPILATION FAILED")
            sys.exit(1)

        # Build DLL
        if not build(clean=do_clean):
            print("\n  BUILD FAILED")
            sys.exit(1)

        # Commit hash only after successful build
        commit_hash()
        print("  Build fingerprint saved")

    # Deploy
    if not no_deploy:
        deploy(force=force)

    # Launch if requested
    if launch:
        launch_game()

    if open_dir:
        subprocess.Popen(['explorer', str(GAME_DIR)])

    timer.summary()

if __name__ == '__main__':
    main()
