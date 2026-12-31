#!/usr/bin/env python3
"""mcla_mission_graph.py - bounded, clean-room parser for MCLA career mission XMLs.

Reads BYO-local extracted files (default under K:/art/mcla_extract) and writes a
graph model + draft series.ini + README into a local output dir (also K:).
No network access. No repo assets are read or written. Fail-closed on any parse
error: a bad file becomes a `blocked` record, never a guess.

Usage:
    python tools/race/mcla_mission_graph.py
    python tools/race/mcla_mission_graph.py --missions-dir <dir> --out-dir <dir>
"""
from __future__ import annotations

import argparse
import datetime as _dt
import hashlib
import json
import os
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

# ---------------------------------------------------------------- safety caps
MAX_FILES = 400                    # source mission XMLs
MAX_FILE_BYTES = 512 * 1024        # per file
MAX_TOTAL_BYTES = 8 * 1024 * 1024  # whole source pass
MAX_RACE_IDS = 2000                # race index lines
MAX_DEPTH = 16                     # prereq graph depth
MAX_EVENTS_PER_SERIES = 16         # mirrors RaceData_ParseSeriesBuffer
GAME_SERIES_CAP = 16               # race_data.cpp cap; draft is NOT merged yet
MAX_SERIES = 128                   # draft output cap (BYO-local review file)
MAX_ID_LEN = 47                    # series/event id < 48 chars
SAFE_ID = re.compile(r"^[a-z0-9][a-z0-9_.-]*$")
FORBIDDEN_XML = (b"<!DOCTYPE", b"<!ENTITY")

DEFAULT_MISSIONS = Path(r"K:/art/mcla_extract/cache/tune/career/missions")
DEFAULT_RACE_INDEX = Path(r"K:/art/mcla_extract/cache/tune/race/0x0f1f4d8d")
DEFAULT_OUT = Path(r"K:/art/mcla_extract/mission_graph")

CHAMPION_MARKERS = ("CHAMP", "TOURNAMENT", "DISTRICT_CHAMPS", "BESTOF")


# ------------------------------------------------------------------ helpers
def _slug(text: str) -> str:
    """Lower-case safe id limited to the race_data series/event charset."""
    s = re.sub(r"[^A-Za-z0-9_.-]+", "_", text.strip()).strip("_.-").lower()
    if not s:
        s = "x"
    if not s[0].isalnum():
        s = "m" + s
    return s[:MAX_ID_LEN]


def _inside(root: Path, candidate: Path) -> bool:
    try:
        candidate.resolve().relative_to(root.resolve())
        return True
    except ValueError:
        return False


def _text(node: ET.Element | None) -> str:
    if node is None:
        return ""
    return (node.text or "").strip()


def _content(node: ET.Element | None) -> str:
    """Value of a <tag content="ascii">VALUE</tag> or <tag value="V"> leaf."""
    if node is None:
        return ""
    if node.text and node.text.strip():
        return node.text.strip()
    return (node.get("value") or node.get("content") or "").strip()


def _flag(node: ET.Element | None) -> bool:
    return (node is not None and (node.get("value") or "").lower() == "true")


def _child(root: ET.Element, tag: str) -> ET.Element | None:
    return root.find(tag)


def _items(list_node: ET.Element | None) -> list[ET.Element]:
    if list_node is None:
        return []
    return [it for it in list_node.findall("Item")]


def _norm_event(raw: str) -> str:
    """Normalise event id case (source has typos like RACE_EvENT)."""
    return raw.strip().upper()


# ------------------------------------------------------------- condition map
def _condition(item: ET.Element) -> dict:
    ctype = item.get("type") or "unknown"
    out: dict = {"type": ctype}
    for tag in ("szEventId", "szStatId", "szStatType", "szMissionId",
                "szIdentifier", "szDistrict", "szRaceType", "szRaceSubType",
                "szHeuristic", "szExperienceSystem"):
        node = item.find(tag)
        if node is not None:
            key = tag[2:].lower() if tag.startswith("sz") else tag
            out[key] = _content(node)
    for tag in ("nStatSubId", "nStatValue", "nTally", "nMinimumPlacement",
                "nExperienceAmount"):
        node = item.find(tag)
        if node is not None:
            try:
                out[tag[1:].lower()] = int((node.get("value") or "0").strip())
            except ValueError:
                out[tag[1:].lower()] = None
                out.setdefault("unknown_fields", []).append(tag)
    if "event_id" in out:
        out["event_norm"] = _norm_event(out["event_id"])
        if out["event_norm"] != out["event_id"].strip():
            out["event_case_anomaly"] = True
    return out


def _requirement(requirement_item: ET.Element) -> dict:
    out: dict = {
        "type": requirement_item.get("type") or "",
        "target_id": None,
        "description_id": _content(requirement_item.find("szDescriptionId")),
        "always_hidden": _flag(requirement_item.find("bAlwaysHidden")),
        "init_validation": _flag(requirement_item.find("bInitValidation")),
        "allow_update": _flag(requirement_item.find("bAllowUpdate")),
        "conditions": [],
        "rewards": [],
    }
    ntarget = requirement_item.find("nTargetId")
    if ntarget is not None:
        try:
            out["target_id"] = int(ntarget.get("value") or "0")
        except ValueError:
            out["target_id"] = None
    for cond in _items(requirement_item.find("aConditions")):
        out["conditions"].append(_condition(cond))
    for rew in _items(requirement_item.find("aRewards")):
        out["rewards"].append(_reward(rew))
    return out


def _reward(item: ET.Element) -> dict:
    ctype = item.get("type") or "unknown"
    out: dict = {
        "type": ctype,
        "hidden": _flag(item.find("bHidden")),
        "give_immediately": _flag(item.find("bGiveImmediately")),
    }
    field_map = {
        "mcRewardMission": ("szMissionId", "mission_id"),
        "mcRewardCar": ("szCarName", "car_name"),
        "mcRewardScript": ("szScriptName", "script_name"),
        "mcRewardAchievement": ("szStatName", "stat_name"),
        "mcRewardUserInterface": ("szStringId", "string_id"),
    }
    node = item.find("szTransitionState")
    if node is not None:
        out["transition_state"] = _content(node)
    if item.find("szTextureName") is not None:
        out["texture_name"] = _content(item.find("szTextureName"))
    if item.find("bIgnoreEvents") is not None:
        out["ignore_events"] = _flag(item.find("bIgnoreEvents"))
    if item.find("bConfigUsable") is not None:
        out["config_usable"] = _flag(item.find("bConfigUsable"))
    if ctype in field_map:
        tag, key = field_map[ctype]
        out[key] = _content(item.find(tag))
    return out


def _event(item: ET.Element) -> dict:
    scripts = [_content(n) for n in _items(item.find("aScriptNames"))]
    return {
        "event_description": _content(item.find("szEventDescription")),
        "priority": int((item.find("nPriority").get("value") or "0")
                        if item.find("nPriority") is not None else 0),
        "consume": _flag(item.find("bConsume")),
        "active_state": _content(item.find("szActiveState")),
        "heuristic": _content(item.find("szHeuristic")),
        "career_script": _flag(item.find("bCareerScript")),
        "script_names": [s for s in scripts if s],
    }


# --------------------------------------------------------------- file reader
class Blocked(Exception):
    pass


def _read_mission_file(path: Path, remaining: int) -> bytes:
    if not path.is_file() or path.suffix.lower() != ".xml":
        raise Blocked("not_xml")
    if path.is_symlink() or not _inside(path.parent, path):
        raise Blocked("path_escape")
    try:
        size = path.stat().st_size
    except OSError as exc:
        raise Blocked(f"stat_failed:{exc.__class__.__name__}")
    if size > MAX_FILE_BYTES:
        raise Blocked("too_large")
    if size > remaining:
        raise Blocked("total_budget_exceeded")
    try:
        raw = path.read_bytes()
    except OSError as exc:
        raise Blocked(f"read_failed:{exc.__class__.__name__}")
    head = raw[:4096].upper()
    if any(tok in head for tok in FORBIDDEN_XML):
        raise Blocked("xml_dtd_or_entity")
    return raw


def parse_mission(path: Path, remaining: int) -> dict:
    raw = _read_mission_file(path, remaining)
    try:
        root = ET.fromstring(raw.decode("utf-8-sig"))
    except (ET.ParseError, UnicodeDecodeError) as exc:
        raise Blocked(f"parse_failed:{exc.__class__.__name__}")
    if root.tag != "mcMission":
        raise Blocked(f"unexpected_root:{root.tag}")
    mid = _content(root.find("szId"))
    if not mid:
        raise Blocked("missing_szId")

    prereq_items = _items(root.find("aPrerequisites"))
    obj_items = _items(root.find("aObjectives"))
    rew_items = _items(root.find("aRewards"))
    evt_items = _items(root.find("aEvents"))

    return {
        "id": mid,
        "file": path.name,
        "title_id": _content(root.find("szTitleId")),
        "description_id": _content(root.find("szDescriptionId")),
        "hookman_id": _content(root.find("szHookmanNameId")),
        "district": _content(root.find("szDistrictName")) or "Unknown",
        "flags": {
            "always_hidden": _flag(root.find("bAlwaysHidden")),
            "auto_start": _flag(root.find("bAutoStart")),
            "interaction_start": _flag(root.find("bInteractionStart")),
            "auto_complete": _flag(root.find("bAutoComplete")),
            "interaction_complete": _flag(root.find("bInteractionComplete")),
            "should_update": _flag(root.find("bShouldUpdate")),
            "repeatable": _flag(root.find("bRepeatable")),
            "downloadable_bitfield": (_content(root.find("nDownloadableBitfield"))
                                      or None),
        },
        "active_state": _content(root.find("szActiveStateName")),
        "directory": _content(root.find("szDirectory")),
        "prerequisites": [_requirement(r) for r in prereq_items],
        "objectives": [_requirement(r) for r in obj_items],
        "rewards": [_reward(r) for r in rew_items],
        "events": [_event(e) for e in evt_items],
        "reminders": [_content(r.find("szReminderId")) for r in
                      _items(root.find("aReminders"))
                      if _content(r.find("szReminderId"))],
        "sha256": hashlib.sha256(raw).hexdigest()[:16],
    }


def parse_race_index(path: Path) -> tuple[list[dict], list[str]]:
    notes: list[str] = []
    ids: list[dict] = []
    if not path.is_file() or not _inside(path.parent, path):
        return ids, ["race_index_missing"]
    if path.stat().st_size > MAX_FILE_BYTES * 8:
        return ids, ["race_index_too_large"]
    text = path.read_bytes().decode("utf-8", errors="replace")
    current: dict | None = None
    for line in text.splitlines():
        line = line.strip()
        if line == "Race":
            if len(ids) >= MAX_RACE_IDS:
                notes.append("race_index_truncated")
                break
            current = {"raw": "", "district": "", "type": "", "name": ""}
            continue
        if current is not None and line.startswith("Id"):
            rid = line.split(None, 1)[1].strip() if len(line.split()) > 1 else ""
            current["raw"] = rid
            parts = rid.split("/")
            if len(parts) >= 5 and parts[0] == "game" and parts[1] == "Race":
                current["district"], current["type"], current["name"] = (
                    parts[2], parts[3], parts[4])
            else:
                notes.append("unparsed_race_id:" + rid[:64])
            ids.append(current)
            current = None
            continue
        if line == "}":
            current = None
    seen = set()
    for entry in ids:
        seen.add(entry["raw"])
    notes.append(f"race_index_unique={len(seen)}")
    return ids, notes


# ------------------------------------------------------------------ graph ops


def _link_missions(mission: dict) -> list[str]:
    """Outgoing mcConditionMission prereq mission ids (normalised list)."""
    out: list[str] = []
    for group in ("prerequisites", "objectives"):
        for req in mission[group]:
            for cond in req["conditions"]:
                if cond["type"] == "mcConditionMission" and cond.get("mission_id"):
                    out.append(cond["mission_id"])
    return out


def _reward_missions(mission: dict) -> list[str]:
    out: list[str] = []
    for grp in ("rewards",):
        for rew in mission[grp]:
            if rew["type"] == "mcRewardMission" and rew.get("mission_id"):
                out.append(rew["mission_id"])
    for group in ("prerequisites", "objectives"):
        for req in mission[group]:
            for rew in req.get("rewards", []):
                if rew["type"] == "mcRewardMission" and rew.get("mission_id"):
                    out.append(rew["mission_id"])
    return out


def _has_race_objective(mission: dict) -> bool:
    return any(c["type"] == "mcConditionTallyRace"
               for req in mission["objectives"] for c in req["conditions"])


def _series_complete_ids(mission: dict) -> list[str]:
    return [c["identifier"] for req in mission["objectives"]
            for c in req["conditions"]
            if c.get("event_norm") == "SERIES_COMPLETE" and c.get("identifier")]


def compute_tiers(missions: dict[str, dict]) -> dict[str, int]:
    memo: dict[str, int] = {}

    def depth(mid: str, stack: frozenset) -> int:
        if mid in memo:
            return memo[mid]
        if mid not in missions or len(stack) >= MAX_DEPTH:
            return 0
        deps = [d for d in _link_missions(missions[mid]) if d in missions
                and d not in stack]
        if not deps:
            memo[mid] = 0
            return 0
        val = 1 + max(depth(d, stack | {mid}) for d in deps)
        memo[mid] = min(val, MAX_DEPTH)
        return memo[mid]

    for mid in missions:
        depth(mid, frozenset())
    return memo


def build_series(missions: dict[str, dict], tiers: dict[str, int]) -> list[dict]:
    """Conservative draft series: 1:1 for race-bearing / championship missions,
    plus one district aggregate per known district."""
    blocks: list[dict] = []
    used_ids: set[str] = set()

    def add(block: dict) -> None:
        if len(blocks) >= MAX_SERIES:
            return
        if block["id"] in used_ids or not SAFE_ID.match(block["id"]):
            return
        used_ids.add(block["id"])
        blocks.append(block)

    for mid in sorted(missions):
        m = missions[mid]
        is_race = _has_race_objective(m)
        is_champ = any(tok in mid.upper() for tok in CHAMPION_MARKERS)
        is_series_host = bool(_series_complete_ids(m))
        if not (is_race or is_champ or is_series_host):
            continue
        prereq_missions = [d for d in _link_missions(m) if d in missions]
        events = [mid]
        for d in _reward_missions(m):
            if d in missions and len(events) < MAX_EVENTS_PER_SERIES:
                events.append(d)
        block = {
            "id": _slug("mcla_" + mid),
            "title": m["title_id"] or mid,
            "requires": ("tier:%d" % max(tiers.get(mid, 0) - 1, 0))
                        if prereq_missions else "always",
            "tier": tiers.get(mid, 0),
            "events": events[:MAX_EVENTS_PER_SERIES],
            "boss": events[0],
            "kind": "championship" if is_champ or is_series_host else "race_tally",
            "source_mission": mid,
            "district": m["district"],
            "prereq_missions": prereq_missions,
            "series_complete_ids": _series_complete_ids(m),
        }
        add(block)

    by_district: dict[str, list[str]] = {}
    for mid in sorted(missions):
        m = missions[mid]
        if _has_race_objective(m) or any(tok in mid.upper() for tok in
                                         ("TOURNAMENT", "BESTOF", "CHAMP")):
            by_district.setdefault(m["district"], []).append(mid)
    for district in sorted(by_district):
        if district in ("Unknown", ""):
            continue
        members = by_district[district][:MAX_EVENTS_PER_SERIES]
        add({
            "id": _slug("mcla_district_" + district),
            "title": f"MCLA {district} Career Draft",
            "requires": "always",
            "tier": 0,
            "events": members,
            "boss": members[-1],
            "kind": "district_aggregate",
            "source_mission": "",
            "district": district,
            "prereq_missions": [],
            "series_complete_ids": [],
        })
    return blocks


def render_ini(blocks: list[dict], generated: str) -> str:
    lines = [
        "; series_draft.ini - DRAFT from tools/race/mcla_mission_graph.py",
        f"; generated {generated} -- BYO-local, not for merge into race_packs.",
        "; ids are namespaced mcla_* and reference mission ids as events.",
        "",
    ]
    for b in blocks:
        lines.append(f"[series.{b['id']}]")
        lines.append(f"; source={b['source_mission'] or '(district group)'} "
                     f"kind={b['kind']} tier={b['tier']}")
        lines.append(f"title={b['title']}")
        lines.append(f"requires={b['requires']}")
        lines.append(f"events={','.join(b['events'])}")
        lines.append(f"boss={b['boss']}")
        lines.append("points=10,6,4,2")
        lines.append(f"[next]")
        lines.append(f"tier=tier:{min(b['tier'] + 1, MAX_DEPTH)}")
        lines.append("")
    return "\n".join(lines) + "\n"


def render_readme(counts: dict, generated: str) -> str:
    return f"""# MCLA mission graph (BYO-local draft)

Generated {generated} by `tools/race/mcla_mission_graph.py`.
Input: local extraction `K:/art/mcla_extract/cache/tune/career/missions` +
`K:/art/mcla_extract/cache/tune/race/0x0f1f4d8d`. Not committed, no assets.

Counts: parsed={counts['parsed']} blocked={counts['blocked']} series={counts['series']} races={counts['races']}

## Field mapping (missions.json -> game concept)

| missions.json field | MCLA source | target use |
|---|---|---|
| id | `szId` | stable mission key (series events) |
| title_id/description_id | `szTitleId`/`szDescriptionId` | localisation keys (unresolved text) |
| district | `szDistrictName` | district tag |
| prerequisites[].conditions[] | `mcConditionMission`, `mcConditionStat`, `mcConditionTallyMission`, `mcConditionString`, `mcConditionExperience` | unlock gate (mission chain / stat tally) |
| objectives[].conditions[] | `mcConditionTallyRace` (tally, race_type, race_sub_type, minimum_placement, district), `mcConditionString` | win condition / race constraint |
| rewards[] | `mcRewardMission` -> unlock mission, `mcRewardCar`, `mcRewardScript`, `mcRewardAchievement`, `mcRewardUserInterface` | progression + unlocks |
| events[].script_names[] | `aEvents` `mcMissionEventScript` | SCO script refs (compiled; names only) |
| reminder_ids | `szReminderId` | HUD reminder key |
| tier (derived) | prereq graph depth via `mcConditionMission` | series tier hint |

## series_draft.ini

Draft only. One block per race-bearing/championship mission (`mcla_<mission_id>`)
plus one aggregate block per district (`mcla_district_<name>`). `events=` holds the
mission id first, then `mcRewardMission` unlocks that resolve to parsed missions.
`requires` is `always` for root nodes or `tier:<n-1>` from derived depth.
`tier` values are graph hints, not game-authored tiers.
"""


# ---------------------------------------------------------------------- main
def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--missions-dir", type=Path, default=DEFAULT_MISSIONS)
    ap.add_argument("--race-index", type=Path, default=DEFAULT_RACE_INDEX)
    ap.add_argument("--out-dir", type=Path, default=DEFAULT_OUT)
    ap.add_argument("--dry-run", action="store_true",
                    help="parse only; do not write files")
    args = ap.parse_args(argv)

    generated = _dt.datetime.now(_dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    missions_dir, out_dir = args.missions_dir, args.out_dir
    if not missions_dir.is_dir():
        print(f"ERROR: missions dir not found: {missions_dir}", file=sys.stderr)
        return 2

    missions: dict[str, dict] = {}
    blocked: list[dict] = []
    duplicates: list[str] = []
    total_bytes = 0
    files = sorted(p for p in missions_dir.iterdir() if p.suffix.lower() == ".xml")
    files = files[:MAX_FILES]
    for path in files:
        remaining = MAX_TOTAL_BYTES - total_bytes
        try:
            m = parse_mission(path, remaining)
        except Blocked as exc:
            blocked.append({"file": path.name, "reason": str(exc)})
            continue
        if m["id"] in missions:
            duplicates.append(m["id"])
            continue
        missions[m["id"]] = m
        total_bytes += path.stat().st_size

    races, race_notes = parse_race_index(args.race_index)
    tiers = compute_tiers(missions)
    for mid, m in missions.items():
        m["tier"] = tiers.get(mid, 0)
        m["race_objective"] = _has_race_objective(m)
    blocks = build_series(missions, tiers)

    counts = {
        "files_seen": len(files),
        "parsed": len(missions),
        "blocked": len(blocked),
        "duplicates": len(duplicates),
        "series": len(blocks),
        "races": len(races),
        "total_bytes": total_bytes,
    }
    model = {
        "schema": "mcla_mission_graph/v1",
        "generated_utc": generated,
        "source": str(missions_dir),
        "counts": counts,
        "race_index_notes": race_notes,
        "missions": [missions[k] for k in sorted(missions)],
        "blocked": blocked,
        "series_draft": blocks,
    }

    if not args.dry_run:
        out_dir.mkdir(parents=True, exist_ok=True)
        for name, payload in (
            ("missions.json", json.dumps(model, indent=1, sort_keys=False) + "\n"),
            ("series_draft.ini", render_ini(blocks, generated)),
            ("README.md", render_readme(counts, generated)),
        ):
            dest = out_dir / name
            if not _inside(out_dir, dest):
                print(f"ERROR: refusing to write outside out-dir: {dest}",
                      file=sys.stderr)
                return 3
            dest.write_text(payload, encoding="utf-8")

    print(json.dumps(counts, sort_keys=True))
    print(f"series_ids={[b['id'] for b in blocks]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
