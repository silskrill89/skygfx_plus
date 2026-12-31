#!/usr/bin/env python3
"""scrape_la1992_refs.py — clean-room reference scraper for the 'Los Santos 1992' art/reference structure.

Purpose
-------
Collect openly-licensed photographs (Wikimedia Commons / NARA / public-domain) of 1992 Los Angeles
and its directly-correlated landmarks, then file them into a provenance-first reference tree that
mirrors the GTA San Andreas (Los Santos, 1992) fiction:

    <out>/police/       LAPD / National Guard / cruisers / officers / checkpoints
    <out>/civilian/     residents, crowds, bystanders, bystander vehicles
    <out>/fire_riot/    fires, smoke, looting, aftermath, riots (the game's 1992 backdrop)
    <out>/landmarks/    direct architecture/landmark correlates (Vinewood sign, Griffith, City Hall,
                        Capitol Records, LAX, Watts Towers, Sixth St Viaduct, Union Station, Venice,
                        Santa Monica Pier, downtown skyline ...)
    <out>/streets/      street, boulevard, neighborhood, corner scenes
    <out>/vehicles/     civilian vehicles, traffic, taxis
    <out>/signage/      billboards, neon, storefronts, market signs (GTA SA's signage art)
    <out>/water/        beach, pier, ocean, LA river, harbour, canals
    <out>/other/        remaining direct 1992-LA material

Every downloaded file lands in exactly one folder and is recorded in `<out>/manifest.jsonl`
and `<out>/REFERENCES.md` with:
  - Commons title / source page / direct download URL
  - author / license / date
  - provenance query or category (so we can tell *where* the data came from)
  - GTA San Andreas correlation tags (district / landmark / class) + confidence

Only files that match a direct correlation rule are accepted:
  1) from a 1992 Los Angeles / Rodney King / LA riots category, or
  2) a search hit whose title/description/categories contain 1992/1991-1993 + Los Angeles, or
  3) a named landmark from the explicit GTA-SA <-> real-LA table (with year/LA context).
Generic unrelated LA images are skipped (`--permissive` disables strict filtering).

Clean-room / licence: this script never touches game assets. It downloads only Wikimedia Commons
files and records the license + author for each. Downloaded images are BYO art references, not
redistributed with the mod. Be polite to the Commons API: default delay 0.4 s and exponential
backoff on HTTP 429.

Usage examples
--------------
    python tools/refs/scrape_la1992_refs.py --dry-run
    python tools/refs/scrape_la1992_refs.py --out "K:/art/refs/la/1992_refs"
    python tools/refs/scrape_la1992_refs.py --limit 60 --max-per-query 8
    python tools/refs/scrape_la1992_refs.py --no-search --limit 200
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
import os
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from dataclasses import dataclass, field
from typing import Any, Dict, Iterable, List, Optional, Sequence, Tuple

API = "https://commons.wikimedia.org/w/api.php"
USER_AGENT = "skygfx_la1992_refs/1.0 (local art reference collection; clean-room research; contact: local user)"

# ---------------------------------------------------------------------------
# Direct correlation table: GTA SA (Los Santos, 1992) -> real 1992 Los Angeles
# ---------------------------------------------------------------------------
# Each entry: (district_or_landmark, [direct keywords], [gta_tags])
LANDMARK_MAP: List[Tuple[str, Sequence[str], Sequence[str]]] = [
    ("Vinewood / Hollywood Sign", ["hollywood sign", "vinewood sign", "hollywood"], ["vinewood", "landmark", "hills"]),
    ("Vinewood / Capitol Records", ["capitol records", "capitol tower"], ["vinewood", "landmark", "music"]),
    ("Vinewood / Hollywood Boulevard", ["hollywood boulevard", "walk of fame", "hollywood blvd"], ["vinewood", "street", "signage"]),
    ("Mulholland / Griffith Observatory", ["griffith observatory", "griffith park", "observatory"], ["mulholland", "landmark", "hills"]),
    ("Mulholland Drive", ["mulholland"], ["mulholland", "hills", "road"]),
    ("Downtown / Los Santos City Hall", ["los angeles city hall", "city hall"], ["commerce", "landmark", "civic"]),
    ("Downtown / US Bank Tower", ["us bank tower", "first interstate", "library tower", "wilshire grand", "gas company tower", "downtown los angeles skyline", "skyline"], ["commerce", "downtown", "skyline"]),
    ("Downtown / Sixth Street Viaduct", ["sixth street viaduct", "sixth street bridge", "6th street viaduct"], ["east los santos", "bridge", "landmark"]),
    ("Downtown / Union Station", ["union station"], ["commerce", "landmark", "rail"]),
    ("Downtown / Olvera Street & Chinatown", ["olvera street", "chinatown"], ["commerce", "street", "signage"]),
    ("East Los Santos / Boyle Heights & 6th St", ["boyle heights", "east los angeles", "east la", "sixth street", "6th street", "brooklyn avenue"], ["east los santos", "street", "neighborhood"]),
    ("East Los Santos / Pico-Union & Westlake", ["pico-union", "westlake", "macarthur park", "wilshire"], ["east los santos", "street", "neighborhood"]),
    ("Idlewood / South Central Los Angeles", ["south central", "south los angeles", "south la", "compton", "watts", "carson", "inglewood"], ["idlewood", "ganton", "neighborhood"]),
    ("Ganton / Watts Towers", ["watts towers", "watts tower"], ["ganton", "idlewood", "landmark"]),
    ("Ganton / Florence & Normandie", ["florence avenue", "florence ave", "normandie avenue", "normandie ave"], ["ganton", "idlewood", "riot"]),
    ("Marina / Venice Beach & Boardwalk", ["venice beach", "venice boardwalk", "boardwalk", "venice canal"], ["marina", "santa maria beach", "water", "street"]),
    ("Santa Maria Beach / Santa Monica Pier", ["santa monica pier", "santa monica beach", "palisades park"], ["santa maria beach", "water", "landmark"]),
    ("Los Santos International / LAX", ["lax", "los angeles international airport", "los angeles airport"], ["lax", "landmark", "transport"]),
    ("Rodeo / Beverly Hills & Rodeo Drive", ["rodeo drive", "beverly hills"], ["rodeo", "street", "signage"]),
    ("Los Santos River / LA River", ["los angeles river", "la river"], ["water", "terrain", "east los santos"]),
    ("Los Santos Harbour / Port of LA", ["port of los angeles", "san pedro", "long beach harbour", "long beach harbor", "harbor", "harbour"], ["ocean docks", "water", "industrial"]),
    ("Verona Beach / Santa Monica & Venice coast", ["santa monica", "venice", "malibu", "pacific coast highway", "pch"], ["verona beach", "water", "coast"]),
]

# Direct 1992-LA event terms (all files matching these are accepted by definition)
RIOT_TERMS = [
    "1992 los angeles", "1992 la riots", "1992 los angeles riots", "rodney king", "rodney king riots",
    "la riots", "los angeles riots", "los angeles riot", "1992 riot", "king verdict", "april 1992",
    "florence and normandie", "florence avenue", "national guard", "lapd", "looting", "aftermath",
]

POLICE_TERMS = [
    "lapd", "police", "officer", "patrol", "cruiser", "sheriff", "national guard", "army",
    "soldier", "swat", "police car", "police department", "chp", "law enforcement", "trooper",
    "policeman", "policewoman", "military", "guard", "paddy wagon", "patrol car",
]
CIVILIAN_TERMS = [
    "civilian", "resident", "community", "crowd", "bystander", "citizen", "shopper", "people",
    "person", "man", "woman", "child", "children", "family", "protest", "protester", "demonstrat",
    "pedestrian", "onlooker", "volunteer", "worker",
]
FIRE_TERMS = [
    "riot", "fire", "burning", "burn", "smoke", "arson", "loot", "damage", "aftermath", "destroyed",
    "destruction", "protest", "unrest", "verdict", "rodney", "flames", "blaze", "ruin", "charred",
]
STREET_TERMS = [
    "street", "boulevard", "avenue", "road", "sidewalk", "corner", "downtown", "neighborhood",
    "district", "intersection", "block", "alley", "drive", "blvd", "ave", "crosswalk",
]
VEHICLE_TERMS = [
    "car", "auto", "truck", "bus", "vehicle", "van", "motorcycle", "motorbike", "bike", "taxi",
    "traffic", "sedan", "coupe", "pickup", "truck", "suv", "minivan", "limousine",
]
SIGNAGE_TERMS = [
    "sign", "billboard", "neon", "storefront", "shop", "market", "store", "advertisement",
    "marquee", "poster", "banner", "logo", "signage",
]
WATER_TERMS = [
    "beach", "pier", "ocean", "canal", "river", "harbor", "harbour", "port", "waterfront",
    "coast", "shore", "seaside", "boardwalk", "marina", "dock",
]
ENTITY_STOPWORDS = {"file", "jpg", "jpeg", "png", "the", "of", "in", "on", "at", "and", "to", "a", "an"}

# Categories whose entire membership is relevant to 1992 Los Angeles
CATEGORY_SEEDS = [
    "Category:1992 Los Angeles riots",
    "Category:1992 in Los Angeles",
    "Category:1992 at Los Angeles International Airport",
    "Category:Rodney King",
    "Category:Los Angeles in the 1990s",
    "Category:1992 in California",
]

# Focused search queries: year + place/landmark (Commons search honours filetype:bitmap)
SEARCH_QUERIES = [
    'Los Angeles 1992 filetype:bitmap',
    'Los Angeles riots 1992 filetype:bitmap',
    'LA riots 1992 filetype:bitmap',
    'Los Angeles April 1992 filetype:bitmap',
    'Los Angeles 1991 filetype:bitmap',
    'Los Angeles 1990 filetype:bitmap',
    'Los Angeles 1993 filetype:bitmap',
    'Los Angeles 1994 filetype:bitmap',
    'Downtown Los Angeles 1992 filetype:bitmap',
    'Los Angeles skyline 1992 filetype:bitmap',
    'Hollywood 1992 filetype:bitmap',
    'Hollywood Sign 1992 filetype:bitmap',
    'Hollywood Boulevard 1992 filetype:bitmap',
    'Griffith Observatory 1992 filetype:bitmap',
    'Los Angeles City Hall 1992 filetype:bitmap',
    'Watts Towers 1992 filetype:bitmap',
    'Venice Beach 1992 filetype:bitmap',
    'Santa Monica Pier 1992 filetype:bitmap',
    'Capitol Records 1992 filetype:bitmap',
    'LAX 1992 filetype:bitmap',
    'Rodeo Drive 1992 filetype:bitmap',
    'Chinatown Los Angeles 1992 filetype:bitmap',
    'Olvera Street 1992 filetype:bitmap',
    'Union Station Los Angeles 1992 filetype:bitmap',
    'South Central Los Angeles 1992 filetype:bitmap',
    'Boyle Heights 1992 filetype:bitmap',
    'Sixth Street Viaduct 1992 filetype:bitmap',
    'Los Angeles River 1992 filetype:bitmap',
    'Florence Avenue Normandie 1992 filetype:bitmap',
    'Rodney King riots filetype:bitmap',
    'Los Angeles riots aftermath filetype:bitmap',
    'Los Angeles riots burning filetype:bitmap',
    'Los Angeles riots National Guard filetype:bitmap',
    'LAPD 1992 filetype:bitmap',
]

MAX_BYTES_FILE = 10 * 1024 * 1024
THUMB_WIDTH = 1920


@dataclass
class Candidate:
    title: str
    provenance: List[str] = field(default_factory=list)
    search_text: str = ""


class CommonsClient:
    def __init__(self, delay: float = 0.4, verbose: bool = True):
        self.delay = max(0.05, delay)
        self.verbose = verbose
        self._last_call = 0.0
        self.requests_made = 0

    def _pace(self) -> None:
        dt = time.time() - self._last_call
        if dt < self.delay:
            time.sleep(self.delay - dt)
        self._last_call = time.time()

    def api(self, params: Dict[str, Any]) -> Dict[str, Any]:
        p = dict(params)
        p["format"] = "json"
        url = API + "?" + urllib.parse.urlencode(p)
        for attempt in range(6):
            self._pace()
            self.requests_made += 1
            try:
                req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
                with urllib.request.urlopen(req, timeout=35) as resp:
                    raw = resp.read()
                return json.loads(raw.decode("utf-8"))
            except urllib.error.HTTPError as e:
                if e.code == 429 or e.code >= 500:
                    wait = min(60.0, (2.0 ** attempt) + 0.7)
                    if self.verbose:
                        print(f"  API HTTP {e.code}; backing off {wait:.1f}s", flush=True)
                    time.sleep(wait)
                    continue
                if self.verbose:
                    print(f"  API HTTP {e.code}: {url[:150]}", flush=True)
                return {}
            except Exception as e:  # noqa: BLE001 - network resilience
                wait = min(20.0, 1.0 + attempt * 1.5)
                if self.verbose:
                    print(f"  API error ({e}); retry in {wait:.1f}s", flush=True)
                time.sleep(wait)
        return {}

    def category_files(self, cat: str, depth: int = 0, max_depth: int = 2, seen: Optional[set] = None) -> List[str]:
        if seen is None:
            seen = set()
        if cat in seen or depth > max_depth:
            return []
        seen.add(cat)
        out: List[str] = []
        cont: Optional[str] = None
        while True:
            p: Dict[str, Any] = {
                "action": "query",
                "list": "categorymembers",
                "cmtitle": cat,
                "cmtype": "file|subcat",
                "cmlimit": 500,
            }
            if cont:
                p["cmcontinue"] = cont
            d = self.api(p)
            for m in d.get("query", {}).get("categorymembers", []):
                t = m["title"]
                if t.startswith("Category:"):
                    out.extend(self.category_files(t, depth + 1, max_depth, seen))
                elif t.startswith("File:"):
                    out.append(t)
            cont = d.get("continue", {}).get("cmcontinue")
            if not cont:
                break
        return out

    def search_files(self, query: str, limit: int) -> List[str]:
        d = self.api(
            {
                "action": "query",
                "list": "search",
                "srsearch": query,
                "srnamespace": 6,
                "srlimit": max(1, min(50, limit)),
            }
        )
        return [x["title"] for x in d.get("query", {}).get("search", []) if x.get("title", "").startswith("File:")]

    def imageinfo(self, titles: Sequence[str]) -> Dict[str, Dict[str, Any]]:
        out: Dict[str, Dict[str, Any]] = {}
        for i in range(0, len(titles), 40):
            batch = [t for t in titles[i:i + 40] if t]
            if not batch:
                continue
            d = self.api(
                {
                    "action": "query",
                    "titles": "|".join(batch),
                    "prop": "imageinfo|categories",
                    "cllimit": 500,
                    "iiprop": "url|mime|size|sha1|extmetadata",
                    "iiurlwidth": THUMB_WIDTH,
                }
            )
            for _pid, page in d.get("query", {}).get("pages", {}).items():
                ii = page.get("imageinfo", [{}])[0] if page.get("imageinfo") else {}
                if ii:
                    ii = dict(ii)
                    ii["_categories"] = [c.get("title", "") for c in page.get("categories", [])]
                    out[page.get("title", "")] = ii
        return out


def _strip_html(v: Any) -> str:
    s = str(v or "")
    s = re.sub(r"<[^>]+>", " ", s)
    s = re.sub(r"&[a-zA-Z#0-9]+;", " ", s)
    return re.sub(r"\s+", " ", s).strip()


def _md_value(em: Dict[str, Any], key: str) -> str:
    entry = em.get(key)
    if isinstance(entry, dict):
        return _strip_html(entry.get("value", ""))
    return _strip_html(entry)


def extract_meta(t: str, ii: Dict[str, Any]) -> Dict[str, Any]:
    em = ii.get("extmetadata", {}) or {}
    return {
        "title": t,
        "mime": ii.get("mime", ""),
        "size": int(ii.get("size", 0) or 0),
        "sha1": ii.get("sha1", ""),
        "url": ii.get("url", ""),
        "thumburl": ii.get("thumburl", ""),
        "date": _md_value(em, "DateTimeOriginal")[:60],
        "license": _md_value(em, "LicenseShortName") or "unknown",
        "artist": _md_value(em, "Artist") or _md_value(em, "Credit") or "unknown",
        "credit": _md_value(em, "Credit")[:200],
        "description": _md_value(em, "ImageDescription")[:400],
        "categories": ii.get("_categories", []),
    }


def _tokenize(s: str) -> List[str]:
    return re.findall(r"[a-z0-9]+", s.lower())


def _has_terms(text: str, terms: Iterable[str]) -> bool:
    t = text.lower()
    return any(term in t for term in terms)


def match_gta_landmarks(text: str) -> List[Dict[str, Any]]:
    low = text.lower()
    hits: List[Dict[str, Any]] = []
    for place, keys, tags in LANDMARK_MAP:
        for k in keys:
            if k in low:
                hits.append({"place": place, "keyword": k, "tags": list(tags)})
                break
    return hits


def direct_correlation(meta: Dict[str, Any]) -> Tuple[bool, List[Dict[str, Any]], str]:
    """Return (accepted, landmark_hits, reason)."""
    text = " ".join(
        [
            meta.get("title", ""),
            " ".join(meta.get("categories", [])),
            meta.get("description", ""),
            meta.get("date", ""),
        ]
    )
    low = text.lower()
    lm = match_gta_landmarks(text)
    has_year = any(y in low for y in ("1992", "1991", "1993", "1990", "1994"))
    has_la = any(x in low for x in ("los angeles", "la,", " la ", "lapd", "hollywood", "santa monica", "venice", "compton", "watts", "lax"))
    has_riot = any(x in low for x in RIOT_TERMS)
    if lm and (has_year or has_la or has_riot):
        return True, lm, "landmark-correlate"
    if has_riot:
        return True, lm, "1992-la-event"
    if has_year and has_la:
        return True, lm, "year+la"
    return False, lm, "no-direct-correlation"


def classify(meta: Dict[str, Any], lm_hits: Sequence[Dict[str, Any]]) -> Tuple[str, List[str]]:
    text = " ".join(
        [
            meta.get("title", ""),
            " ".join(meta.get("categories", [])),
            meta.get("description", ""),
            meta.get("date", ""),
        ]
    )
    tags: List[str] = []
    for hit in lm_hits:
        tags.extend(hit.get("tags", []))
    score = {
        "police": 0,
        "civilian": 0,
        "fire_riot": 0,
        "streets": 0,
        "vehicles": 0,
        "signage": 0,
        "water": 0,
    }
    if _has_terms(text, POLICE_TERMS):
        score["police"] += 3
    if _has_terms(text, CIVILIAN_TERMS):
        score["civilian"] += 2
    if _has_terms(text, FIRE_TERMS):
        score["fire_riot"] += 2
    if _has_terms(text, STREET_TERMS):
        score["streets"] += 1
    if _has_terms(text, VEHICLE_TERMS):
        score["vehicles"] += 1
    if _has_terms(text, SIGNAGE_TERMS):
        score["signage"] += 2
    if _has_terms(text, WATER_TERMS):
        score["water"] += 2
    if lm_hits:
        # Landmark-only art goes to landmarks unless police/fire dominate
        score["landmarks"] = 3 + len(lm_hits)

    # Priority: police and fire riot are provenance classes the user distinguishes; a photo of a
    # burning car with officers is police-classified first if it has police terms, etc.
    priority = ["police", "fire_riot", "water", "signage", "vehicles", "streets", "civilian"]
    best = max(score.items(), key=lambda kv: kv[1])
    if best[1] <= 0:
        return "other", tags
    top = best[0]
    if top == "landmarks":
        return "landmarks", tags
    # If landmark evidence is strong and no strong event/police score, use landmarks
    if score.get("landmarks", 0) >= 3 and score.get(top, 0) <= 2:
        return "landmarks", tags
    return top, tags


def safe_slug(name: str, maxlen: int = 96) -> str:
    name = name.replace("File:", "").strip()
    name = os.path.splitext(name)[0]
    name = re.sub(r"[^A-Za-z0-9._-]+", "_", name).strip("._-")
    if not name:
        name = "image"
    return name[:maxlen]


def ensure_dir(p: str) -> None:
    os.makedirs(p, exist_ok=True)


def load_existing(out: str) -> Tuple[set, List[Dict[str, Any]]]:
    seen_sha = set()
    rows: List[Dict[str, Any]] = []
    mp = os.path.join(out, "manifest.jsonl")
    if os.path.isfile(mp):
        with open(mp, "r", encoding="utf-8") as f:
            for line in f:
                line = line.strip()
                if not line:
                    continue
                try:
                    rec = json.loads(line)
                except Exception:
                    continue
                rows.append(rec)
                sha = rec.get("sha1")
                if sha:
                    seen_sha.add(sha)
    return seen_sha, rows


def append_manifest(out: str, rec: Dict[str, Any]) -> None:
    with open(os.path.join(out, "manifest.jsonl"), "a", encoding="utf-8") as f:
        f.write(json.dumps(rec, ensure_ascii=False) + "\n")


def write_readme(out: str, rows: List[Dict[str, Any]]) -> None:
    counts: Dict[str, int] = {}
    for r in rows:
        counts[r.get("folder", "other")] = counts.get(r.get("folder", "other"), 0) + 1
    with open(os.path.join(out, "REFERENCES.md"), "w", encoding="utf-8") as f:
        f.write("# Los Santos 1992 — Reference Structure (direct correlations)\n\n")
        f.write("Generated by `tools/refs/scrape_la1992_refs.py`. Openly licensed Wikimedia Commons / NARA photos, clean-room art references only.\n\n")
        f.write("## Folder provenance (where the data was taken from)\n\n")
        f.write("| Folder | Meaning in GTA SA (Los Santos 1992) | Count |\n|---|---|---:|\n")
        meaning = {
            "police": "LAPD / National Guard / cruisers / officers / checkpoints (cop data)",
            "civilian": "Residents, crowds, bystanders, civilian life (civilian data)",
            "fire_riot": "Fires, smoke, looting, aftermath, 1992 unrest backdrop",
            "landmarks": "Direct architecture / landmark correlates of Los Santos districts",
            "streets": "Streets, boulevards, neighborhoods, intersections",
            "vehicles": "Civilian vehicles, traffic, taxis",
            "signage": "Billboards, neon, storefronts, market signage",
            "water": "Beach, pier, ocean, river, harbor",
            "other": "Remaining direct 1992 LA material",
        }
        for k in sorted(counts):
            f.write(f"| `{k}/` | {meaning.get(k, '')} | {counts[k]} |\n")
        f.write("\n## GTA SA district / landmark correlation table\n\n")
        for place, keys, tags in LANDMARK_MAP:
            f.write(f"- **{place}** -> tags: `{', '.join(tags)}` (keywords: {', '.join(keys)})\n")
        f.write("\n## Per-image ledger\n\n")
        f.write("See `manifest.jsonl` for source page, license, author, date, provenance query and GTA tags.\n")
        for r in rows:
            f.write(f"- `{r.get('folder')}/{r.get('file')}` — {r.get('title')} ({r.get('license')}; {r.get('reason')})\n")


def download_one(meta: Dict[str, Any], cli: Optional[CommonsClient] = None, verbose: bool = True) -> Optional[bytes]:
    url = meta.get("url", "")
    thumb = meta.get("thumburl", "")
    size = int(meta.get("size", 0) or 0)
    use = url if (size <= MAX_BYTES_FILE or not thumb) else thumb
    attempt = 0
    while attempt < 5:
        attempt += 1
        try:
            if cli is not None:
                cli._pace()
            req = urllib.request.Request(use, headers={"User-Agent": USER_AGENT})
            with urllib.request.urlopen(req, timeout=60) as resp:
                data = resp.read()
            if len(data) < 3000:
                return None
            return data
        except urllib.error.HTTPError as e:
            if e.code in (429, 500, 502, 503, 504):
                wait = min(60.0, 2.0 ** attempt)
                if verbose:
                    print(f"  DL HTTP {e.code}; backoff {wait:.1f}s", flush=True)
                time.sleep(wait)
                continue
            if verbose:
                print(f"  DL HTTP {e.code}: {use[:130]}", flush=True)
            return None
        except Exception as e:  # noqa: BLE001
            wait = min(20.0, 1.0 + attempt * 1.5)
            if verbose:
                print(f"  DL error ({e}); retry {wait:.1f}s", flush=True)
            time.sleep(wait)
    return None


def main(argv: Optional[Sequence[str]] = None) -> int:
    ap = argparse.ArgumentParser(description="Scrape direct-correlation 1992 Los Angeles / GTA SA reference images into a provenance tree.")
    ap.add_argument("--out", default="K:/art/refs/la/1992_refs", help="output root folder")
    ap.add_argument("--limit", type=int, default=0, help="max images to download this run (0 = unlimited)")
    ap.add_argument("--max-per-query", type=int, default=10, help="max search hits per query")
    ap.add_argument("--delay", type=float, default=0.4, help="seconds between Commons API/download calls")
    ap.add_argument("--dry-run", action="store_true", help="print the plan; no network")
    ap.add_argument("--no-search", action="store_true", help="only crawl category seeds, skip search queries")
    ap.add_argument("--no-categories", action="store_true", help="only use search queries, skip category seeds")
    ap.add_argument("--permissive", action="store_true", help="accept search hits without strict direct-correlation check")
    ap.add_argument("--resume", action=argparse.BooleanOptionalAction, default=True, help="skip already-downloaded sha1s from manifest.jsonl")
    ap.add_argument("--quiet", action="store_true")
    args = ap.parse_args(argv)

    if args.dry_run:
        print("PLAN: scrape Wikimedia Commons 1992 Los Angeles / GTA SA direct-correlation references")
        print(f"  out={args.out} limit={args.limit or 'unlimited'} max_per_query={args.max_per_query} delay={args.delay}")
        print("  folders: police/ civilian/ fire_riot/ landmarks/ streets/ vehicles/ signage/ water/ other/")
        print("  category seeds:")
        for c in CATEGORY_SEEDS:
            print("   -", c)
        print("  search queries:")
        for q in SEARCH_QUERIES:
            print("   -", q)
        print("  GTA <-> real LA direct table entries:", len(LANDMARK_MAP))
        return 0

    verbose = not args.quiet
    cli = CommonsClient(delay=args.delay, verbose=verbose)
    ensure_dir(args.out)
    for sub in ("police", "civilian", "fire_riot", "landmarks", "streets", "vehicles", "signage", "water", "other"):
        ensure_dir(os.path.join(args.out, sub))
    seen_sha, rows = (load_existing(args.out) if args.resume else (set(), []))

    cands: Dict[str, Candidate] = {}
    if not args.no_categories:
        for cat in CATEGORY_SEEDS:
            files = cli.category_files(cat, 0, 2)
            if verbose:
                print(f"CAT {cat}: {len(files)} files", flush=True)
            for t in files:
                c = cands.get(t) or Candidate(t)
                if cat not in c.provenance:
                    c.provenance.append(cat)
                cands[t] = c
    if not args.no_search:
        for q in SEARCH_QUERIES:
            files = cli.search_files(q, args.max_per_query)
            if verbose:
                print(f"Q {q}: {len(files)} hits", flush=True)
            for t in files:
                c = cands.get(t) or Candidate(t)
                if q not in c.provenance:
                    c.provenance.append(q)
                cands[t] = c

    if verbose:
        print(f"CANDIDATES: {len(cands)} titles; already downloaded={len(rows)}", flush=True)

    titles = list(cands.keys())
    meta_map: Dict[str, Dict[str, Any]] = {}
    for i in range(0, len(titles), 40):
        batch = titles[i:i + 40]
        part = cli.imageinfo(batch)
        meta_map.update(part)
        if verbose:
            print(f"META {min(i + len(batch), len(titles))}/{len(titles)}", flush=True)

    downloaded = 0
    attempted = 0
    for t in titles:
        if args.limit and downloaded >= args.limit:
            break
        ii = meta_map.get(t)
        if not ii:
            continue
        meta = extract_meta(t, ii)
        mime = meta.get("mime", "")
        if not mime.startswith("image/") or mime in ("image/svg+xml", "image/gif"):
            continue
        ok, lm_hits, reason = direct_correlation(meta)
        if not ok and not args.permissive:
            continue
        folder, gta_tags = classify(meta, lm_hits)
        attempted += 1
        sha = meta.get("sha1", "")
        if args.resume and sha and sha in seen_sha:
            continue
        data = download_one(meta, cli, verbose=verbose)
        if not data:
            continue
        real_sha = hashlib.sha1(data).hexdigest()
        if real_sha in seen_sha:
            continue
        seen_sha.add(real_sha)
        ext = os.path.splitext(urllib.parse.urlparse(meta.get("thumburl") or meta.get("url", "")).path)[1].lower()
        if ext not in (".jpg", ".jpeg", ".png", ".webp"):
            ext = ".jpg"
        slug = safe_slug(t)
        name = slug + ext
        base = slug
        k = 1
        while os.path.exists(os.path.join(args.out, folder, name)):
            base = f"{slug}_{k}"
            name = base + ext
            k += 1
        fp = os.path.join(args.out, folder, name)
        with open(fp, "wb") as f:
            f.write(data)
        rec = {
            "file": name,
            "folder": folder,
            "title": t,
            "mime": mime,
            "date": meta.get("date", ""),
            "license": meta.get("license", "unknown"),
            "artist": meta.get("artist", "unknown"),
            "credit": meta.get("credit", ""),
            "description": meta.get("description", ""),
            "source_page": "https://commons.wikimedia.org/wiki/" + urllib.parse.quote(t.replace(" ", "_")),
            "download_url": meta.get("thumburl") if (meta.get("thumburl") and int(meta.get("size", 0) or 0) > MAX_BYTES_FILE) else meta.get("url", ""),
            "bytes": len(data),
            "sha1": real_sha,
            "provenance": cands[t].provenance,
            "reason": reason,
            "gta_tags": sorted(set(gta_tags)),
            "gta_landmarks": [h["place"] for h in lm_hits],
        }
        append_manifest(args.out, rec)
        rows.append(rec)
        downloaded += 1
        if verbose and downloaded % 5 == 0:
            print(f"DOWNLOADED {downloaded} (attempted={attempted}) -> {folder}/{name}", flush=True)

    write_readme(args.out, rows)
    print(f"DONE downloaded={downloaded} total_manifest={len(rows)} attempts={attempted} api_calls={cli.requests_made} out={args.out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
