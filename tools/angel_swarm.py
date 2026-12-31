#!/usr/bin/env python3
"""angel_swarm.py - self-healing $0/paid model swarm dispatcher (no network calls).
Queue in (docs/plans/overnight-queue.md rows or JSON), JSON manifest out: next N
file-disjoint lanes mapped to model tiers (free angel swarm first, paid for heavy
code). Self-healing: per-model consecutive errors live in a state file (default
free-mode-state.json); 2 consecutive errors lock a model out, cooldown expiry
unlocks it, "not found" marks it dead. Caller reports via --record-error /
--record-success. Cron-safe. Exit: 0 ok, 1 no lanes, 2 error.
  python tools/angel_swarm.py [--lanes 6] [--emit docs/plans/angel-manifest.json]
  python tools/angel_swarm.py --status [--json] | --cron-line
  python tools/angel_swarm.py --record-error MODEL --error-text "429"
  python tools/angel_swarm.py --record-success MODEL | --mark-dead MODEL | --unlock MODEL
"""
from __future__ import annotations
import argparse
import json
import os
import re
import sys
import tempfile
from datetime import datetime, timezone
from pathlib import Path
DEFAULT_QUEUE = Path("docs/plans/overnight-queue.md")
DEFAULT_STATE = Path("free-mode-state.json")
MAX_PER_MODEL = 2
DEFAULT_COOLDOWN = 3600
LOCKOUT_ERRORS = 2
HISTORY_CAP = 100
# model registry (docs/reports/resource-routing-map.md)
BEAM = "opencode-go/beam-contributor"
ICEMAN = "opencode-go/iceman-contributor-free"
NEMOTRON = "openrouter/nvidia/nemotron-3-ultra-550b-a55b:free"
GLM = "openrouter/z-ai/glm-5.2:free"
DS_FLASH_FAST = "opencode-go/deepseek-v4.1-flash-fast"
DS_FLASH = "opencode-go/deepseek-v4.1-flash"
DS_PRO = "opencode-go/deepseek-v4-pro"
MODELS = {
    BEAM: ("free", "$0"), ICEMAN: ("free", "$0"), NEMOTRON: ("free", "$0"),
    GLM: ("free", "$0"), "openrouter/minimax/minimax-m3:free": ("free", "$0"),
    "openrouter/particle-ai/particle-1:free": ("free", "$0"),
    "openrouter/recursive/flint-v1.1:free": ("free", "$0"),
    "openrouter/prime-intellect/intellect-4:free": ("free", "$0"),
    DS_FLASH_FAST: ("paid", "$5"), DS_FLASH: ("paid", "$15"),
    DS_PRO: ("paid", "$50+"), "opencode-go/mimo-v2.6-pro": ("paid", "$50+"),
    "opencode-go/mimo-v2.6-flash": ("paid", "$5"),
}
MODEL_ENTRY_DEFAULTS = (("consecutive_errors", 0), ("total_errors", 0), ("successes", 0),
                        ("locked", False), ("dead", False), ("locked_at", None),
                        ("last_error", None), ("last_update", None))
DEAD_MARKERS = ("not found", "model_not_found", "does not exist", "no such model")
class SwarmError(Exception):
    """Fatal, user-facing error."""
def iso(dt: datetime) -> str:
    return dt.strftime("%Y-%m-%dT%H:%M:%SZ")
# ---- queue parsing ---------------------------------------------------------
def parse_files(cell: str) -> list[str]:
    files = []
    for tok in re.findall(r"`([^`]+)`", cell):
        tok = re.sub(r"^(delete|read-only)\s+", "", tok.strip())
        if "/" in tok:  # path-like only (drops inline symbols/includes)
            files.append(tok.replace("\\", "/").rstrip("/").lower())
    return files
def parse_status(cell: str) -> str:
    low = cell.lower()
    return "done" if "[done" in low else ("blocked" if "[blocked" in low else "open")
def parse_md_queue(path: Path) -> list[dict]:
    try:
        with path.open("r", encoding="utf-8", errors="replace") as f:
            text = f.read()
    except OSError as e:
        raise SwarmError(f"cannot read queue {path}: {e}")
    tasks, sentinel = [], "\x00"
    for line in text.splitlines():
        s = line.strip()
        if not s.startswith("| Q"):
            continue
        cells = [c.strip().replace(sentinel, "|")
                 for c in s.strip("|").replace("\\|", sentinel).split("|")]
        if len(cells) < 8 or not re.fullmatch(r"Q\d+", cells[0]):
            continue
        tasks.append({
            "id": cells[0], "theme": cells[1], "files": parse_files(cells[2]),
            "evidence": cells[3], "acceptance": cells[4],
            "size": (cells[5] or "M").upper()[:1], "risk": cells[6],
            "status": parse_status(cells[7])})
    return tasks
def parse_json_queue(path: Path) -> list[dict]:
    try:
        with path.open("r", encoding="utf-8") as f:
            raw = json.load(f)
    except OSError as e:
        raise SwarmError(f"cannot read queue {path}: {e}")
    except json.JSONDecodeError as e:
        raise SwarmError(f"queue {path} is not valid JSON (line {e.lineno}, col {e.colno}: {e.msg})")
    items = raw.get("tasks") if isinstance(raw, dict) else raw
    if not isinstance(items, list):
        raise SwarmError(f"queue {path}: expected a list or an object with 'tasks'")
    tasks = []
    for i, it in enumerate(items):
        if not isinstance(it, dict) or not it.get("id"):
            raise SwarmError(f"queue {path}: task #{i + 1} missing 'id'")
        files = it.get("files", [])
        if isinstance(files, str):
            files = parse_files("`" + files + "`") if "," not in files else [
                f.strip() for f in files.split(",") if f.strip()]
        tasks.append({
            "id": str(it["id"]), "theme": str(it.get("theme", "")),
            "files": [str(x).replace("\\", "/").rstrip("/").lower() for x in files],
            "evidence": str(it.get("evidence", "")), "acceptance": str(it.get("acceptance", "")),
            "size": str(it.get("size", "M")).upper()[:1],
            "risk": str(it.get("risk", it.get("serial", "disjoint"))),
            "status": parse_status(str(it.get("status", "[ ]")))})
    return tasks
def load_queue(path: Path) -> list[dict]:
    if not path.exists():
        raise SwarmError(f"queue file not found: {path}")
    tasks = parse_json_queue(path) if path.suffix.lower() == ".json" else parse_md_queue(path)
    if not tasks:
        raise SwarmError(f"no task rows found in queue {path}")
    return tasks
# ---- state handling ---------------------------------------------------------
def new_state() -> dict:
    return {"version": 1, "cooldown_seconds": DEFAULT_COOLDOWN, "models": {}, "history": []}
def load_state(path: Path) -> dict:
    if not path.exists():
        return new_state()
    try:
        with path.open("r", encoding="utf-8") as f:
            data = json.load(f)
    except OSError as e:
        raise SwarmError(f"cannot read state {path}: {e}")
    except json.JSONDecodeError as e:
        raise SwarmError(f"state file {path} is not valid JSON (line {e.lineno}, col {e.colno}: "
                         f"{e.msg}); fix it or pass --state")
    if not isinstance(data, dict) or not isinstance(data.get("models", {}), dict):
        raise SwarmError(f"state file {path}: unexpected shape (expected object with 'models')")
    data.setdefault("models", {})
    data.setdefault("history", [])
    data.setdefault("cooldown_seconds", DEFAULT_COOLDOWN)
    return data
def atomic_write_json(path: Path, payload: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, tmp = tempfile.mkstemp(prefix=path.name + ".", suffix=".tmp", dir=str(path.parent))
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            json.dump(payload, f, indent=2, sort_keys=True)
            f.write("\n")
        os.replace(tmp, path)
    except Exception as e:  # cleanup temp on any failure; never leak the handle
        try:
            if os.path.exists(tmp):
                os.unlink(tmp)
        except OSError:
            pass
        if isinstance(e, SwarmError):
            raise
        raise SwarmError(f"cannot write {path}: {e}")
def model_entry(state: dict, model: str) -> dict:
    m = state["models"].setdefault(model, {})
    for k, v in MODEL_ENTRY_DEFAULTS:
        m.setdefault(k, v)
    return m
def push_history(state: dict, event: dict) -> None:
    hist = state.setdefault("history", [])
    hist.append(event)
    del hist[:-HISTORY_CAP]
def model_available(state: dict, model: str, now_ts: float, cooldown: int) -> tuple[bool, str]:
    m = state["models"].get(model)
    if not m:
        return True, ""
    if m.get("dead"):
        return False, "dead"
    if m.get("locked"):
        at = m.get("locked_at")
        if cooldown > 0 and isinstance(at, (int, float)) and now_ts - at >= cooldown:
            return True, ""  # self-heal: cooldown elapsed, allow a retry
        return False, "locked"
    return True, ""
def record_success(state: dict, model: str, note: str, now: datetime) -> None:
    m = model_entry(state, model)
    m["consecutive_errors"] = 0
    m["successes"] = int(m.get("successes", 0)) + 1
    if not m.get("dead"):
        m.update({"locked": False, "locked_at": None})
    m["last_update"] = iso(now)
    push_history(state, {"ts": iso(now), "event": "success", "model": model, "note": note[:200]})
def record_error(state: dict, model: str, error_text: str, now: datetime) -> str:
    m = model_entry(state, model)
    m["consecutive_errors"] = int(m.get("consecutive_errors", 0)) + 1
    m["total_errors"] = int(m.get("total_errors", 0)) + 1
    m["last_error"] = (error_text or "")[:300]
    m["last_update"] = iso(now)
    low = (error_text or "").lower()
    event = "error"
    if any(s in low for s in DEAD_MARKERS):
        m.update({"dead": True, "locked": True, "locked_at": now.timestamp()})
        event = "dead"
    elif m["consecutive_errors"] >= LOCKOUT_ERRORS:
        m.update({"locked": True, "locked_at": now.timestamp()})
        event = "lockout"
    push_history(state, {"ts": iso(now), "event": event, "model": model,
                         "error": (error_text or "")[:200]})
    return event
# ---- routing -----------------------------------------------------------------
def task_kind(t: dict) -> str:
    if "doc" in t["risk"].lower() or (t["files"] and all(f.endswith(".md") for f in t["files"])):
        return "docs"
    return "code"
def candidate_chain(t: dict) -> list[str]:
    if task_kind(t) == "docs":
        return [BEAM, ICEMAN, NEMOTRON, GLM]
    if t["size"] == "L":
        return [DS_FLASH, DS_FLASH_FAST, DS_PRO]
    if t["size"] == "M":
        return [NEMOTRON, ICEMAN, GLM, DS_FLASH_FAST]
    return [ICEMAN, GLM, NEMOTRON, DS_FLASH_FAST]
def file_key_conflicts(a: str, b: str) -> bool:
    if a == b:
        return True
    return (a.endswith("/*") and b.startswith(a[:-1])) or (b.endswith("/*") and a.startswith(b[:-1]))
def select_lanes(tasks: list[dict], state: dict, n: int, now: datetime,
                 cooldown: int) -> tuple[list[dict], list[dict]]:
    lanes, skipped, used, load, ordered_open = [], [], [], {}, None
    for t in tasks:
        if t["status"] != "open":
            continue
        if len(lanes) >= n:
            break
        if "ordered" in t["risk"].lower():
            if ordered_open is not None:
                skipped.append({"task_id": t["id"],
                                "reason": f"ordered-after {ordered_open} (not parallel)"})
                continue
            ordered_open = t["id"]
        conflict = next(((f, by) for f in t["files"] for uf, by in used
                         if file_key_conflicts(f, uf)), None)
        if conflict:
            skipped.append({"task_id": t["id"],
                            "reason": f"file conflict: {conflict[0]} already in {conflict[1]}"})
            continue
        chain = candidate_chain(t)
        pick = next((m for m in chain if load.get(m, 0) < MAX_PER_MODEL
                     and model_available(state, m, now.timestamp(), cooldown)[0]), None)
        if not pick:
            all_paid = all(MODELS.get(m, ("free",))[0] == "paid" for m in chain)
            skipped.append({"task_id": t["id"],
                            "reason": ("queued-paid" if all_paid else "all-models-unavailable")
                            + ": " + ", ".join(chain)})
            continue
        tier, label = MODELS.get(pick, ("free", "$0"))
        lanes.append({
            "task_id": t["id"], "theme": t["theme"], "kind": task_kind(t),
            "size": t["size"], "risk": t["risk"], "files": t["files"],
            "model": pick, "model_tier": tier, "model_tier_label": label,
            "exclusive": "serial" in t["risk"].lower()})
        load[pick] = load.get(pick, 0) + 1
        used.extend((f, t["id"]) for f in t["files"])
    return lanes, skipped
# ---- CLI commands ------------------------------------------------------------
def build_manifest(args, tasks: list[dict], state: dict, now: datetime, cooldown: int) -> dict:
    lanes, skipped = select_lanes(tasks, state, args.lanes, now, cooldown)
    counts = {s: sum(1 for t in tasks if t["status"] == s) for s in ("open", "done", "blocked")}
    load = {}
    for ln in lanes:
        load[ln["model"]] = load.get(ln["model"], 0) + 1
    return {"generated_utc": iso(now), "dry_run": True, "queue": str(args.queue),
            "state": str(args.state), "queue_counts": counts, "max_per_model": MAX_PER_MODEL,
            "lanes": lanes, "model_load": load, "skipped": skipped}
def print_status(args, tasks: list[dict], state: dict, now: datetime, cooldown: int) -> int:
    counts = {s: sum(1 for t in tasks if t["status"] == s) for s in ("open", "done", "blocked")}
    next_open = next((t["id"] for t in tasks if t["status"] == "open"), None)
    models_out, locks = {}, []
    for model in sorted(set(MODELS) | set(state["models"])):
        m = model_entry(state, model)
        ok, why = model_available(state, model, now.timestamp(), cooldown)
        tier, label = MODELS.get(model, ("unknown", "?"))
        models_out[model] = {
            "tier": tier, "tier_label": label, "available": ok, "reason": why,
            "consecutive_errors": m["consecutive_errors"], "total_errors": m["total_errors"],
            "successes": m["successes"], "locked": bool(m.get("locked")),
            "dead": bool(m.get("dead")), "last_error": m.get("last_error")}
        if not ok:
            locks.append({"model": model, "reason": why})
    if args.json:
        print(json.dumps({
            "generated_utc": iso(now), "queue": str(args.queue), "state": str(args.state),
            "state_exists": args.state.exists(), "queue_counts": counts, "next_open": next_open,
            "cooldown_seconds": cooldown, "models": models_out, "unavailable": locks},
            indent=2, sort_keys=True))
        return 0
    print(f"Angel Swarm status - {iso(now)}")
    print(f"Queue: {args.queue}  open={counts['open']} done={counts['done']} "
          f"blocked={counts['blocked']}  next={next_open or '-'}")
    state_note = "" if args.state.exists() else " (absent - fresh state)"
    print(f"State: {args.state}{state_note}  cooldown={cooldown}s  "
          f"lockout={LOCKOUT_ERRORS} consecutive errors  max_per_model={MAX_PER_MODEL}")
    print("Models:")
    for model, info in models_out.items():
        health = "ok" if info["available"] else ("DEAD" if info["dead"] else "LOCKED")
        print(f"  {info['tier_label']:<4} {model:<52} {health:<6} "
              f"consec={info['consecutive_errors']} total_err={info['total_errors']} "
              f"ok={info['successes']}")
        if info["last_error"]:
            print(f"       last_error: {info['last_error'][:100]}")
    if locks:
        print(f"Unavailable: {len(locks)} model(s) rotating out - "
              + ", ".join(f"{x['model']} ({x['reason']})" for x in locks))
    else:
        print("Unavailable: none")
    return 0
def parse_args(argv=None) -> argparse.Namespace:
    p = argparse.ArgumentParser(
        description="Self-healing angel swarm dispatcher (no network calls). Default: dry-run manifest.")
    add = p.add_argument
    add("--queue", type=Path, default=DEFAULT_QUEUE, help="task queue .md or .json")
    add("--state", type=Path, default=DEFAULT_STATE, help="model health state file")
    add("--lanes", type=int, default=6, help="lanes in manifest (default 6)")
    add("--emit", type=Path, default=None, help="write manifest JSON here")
    add("--dry-run", action="store_true", default=True,
        help="dry-run (default): never mutates state; --record-*/--mark-dead/--unlock do")
    add("--status", action="store_true", help="queue + model health summary")
    add("--json", action="store_true", help="JSON output for --status")
    add("--record-error", metavar="MODEL", help="record error (2 consecutive -> lockout)")
    add("--error-text", default="", help="error text for --record-error")
    add("--record-success", metavar="MODEL", help="record success (resets streak)")
    add("--mark-dead", metavar="MODEL", help="mark MODEL dead permanently")
    add("--unlock", metavar="MODEL", help="clear lock/dead state for MODEL")
    add("--cooldown", type=int, default=None, help="lockout cooldown seconds (default 3600)")
    add("--cron-line", action="store_true", help="print a sample crontab line")
    return p.parse_args(argv)
def apply_events(args, state: dict, now: datetime) -> bool:
    mutated = False
    if args.record_error:
        ev = record_error(state, args.record_error, args.error_text, now)
        m = state["models"].get(args.record_error, {})
        print(f"[{ev}] {args.record_error} consec={m.get('consecutive_errors', 0)} "
              f"locked={bool(m.get('locked'))} dead={bool(m.get('dead'))}", file=sys.stderr)
        mutated = True
    if args.record_success:
        record_success(state, args.record_success, "ok", now)
        m = state["models"].get(args.record_success, {})
        print(f"[success] {args.record_success} consec={m.get('consecutive_errors', 0)} "
              f"ok={m.get('successes', 0)}", file=sys.stderr)
        mutated = True
    if args.mark_dead:
        m = model_entry(state, args.mark_dead)
        m.update({"dead": True, "locked": True, "locked_at": now.timestamp(),
                  "last_update": iso(now), "last_error": m.get("last_error") or "marked dead"})
        push_history(state, {"ts": iso(now), "event": "dead", "model": args.mark_dead,
                             "error": "marked dead"})
        print(f"[dead] {args.mark_dead}", file=sys.stderr)
        mutated = True
    if args.unlock:
        m = model_entry(state, args.unlock)
        m.update({"dead": False, "locked": False, "locked_at": None,
                  "consecutive_errors": 0, "last_update": iso(now)})
        push_history(state, {"ts": iso(now), "event": "unlock", "model": args.unlock})
        print(f"[unlock] {args.unlock}", file=sys.stderr)
        mutated = True
    return mutated
def main(argv=None) -> int:
    args = parse_args(argv)
    if args.cron_line:
        print(f"*/15 * * * * cd \"{Path.cwd()}\" && python tools/angel_swarm.py --lanes 6 "
              f"--emit docs/plans/angel-swarm-manifest.json >> angel_swarm.log 2>&1")
        return 0
    if args.lanes < 1:
        raise SwarmError("--lanes must be >= 1")
    now = datetime.now(timezone.utc)
    state = load_state(args.state)
    cooldown = args.cooldown if args.cooldown is not None else int(
        state.get("cooldown_seconds", DEFAULT_COOLDOWN))
    if cooldown < 0:
        raise SwarmError("--cooldown must be >= 0")
    if apply_events(args, state, now):
        state["cooldown_seconds"] = cooldown
        atomic_write_json(args.state, state)
    tasks = load_queue(args.queue)
    if args.status:
        return print_status(args, tasks, state, now, cooldown)
    manifest = build_manifest(args, tasks, state, now, cooldown)
    if args.emit:
        atomic_write_json(args.emit, manifest)
        print(f"manifest written: {args.emit} ({len(manifest['lanes'])} lanes)", file=sys.stderr)
    print(json.dumps(manifest, indent=2, sort_keys=True))
    return 0 if manifest["lanes"] else 1
if __name__ == "__main__":
    try:
        sys.exit(main())
    except SwarmError as e:
        print(f"angel_swarm: error: {e}", file=sys.stderr)
        sys.exit(2)
    except KeyboardInterrupt:
        sys.exit(130)
