#!/usr/bin/env python3
"""Direct Gemini API CLI for the skygfx_plus workflow.

First-party Google Generative Language API using GEMINI_API_KEY /
GOOGLE_GENERATIVE_AI_API_KEY (no middleman, no scraping). Stdlib only.

Usage:
  python tools/gemini_api.py "prompt text" [--model gemini-3.1-flash-preview]
  python tools/gemini_api.py --file question.txt --model gemini-3.1-pro-preview
  python tools/gemini_api.py --models
"""
import argparse
import json
import os
import sys
import urllib.error
import urllib.request

BASE = "https://generativelanguage.googleapis.com/v1beta"
DEFAULT_MODEL = "auto"
FALLBACK_CHAIN = [
    "gemini-3.5-flash-lite",
    "gemini-3.1-flash-lite",
    "gemini-3.8-flash",
    "gemini-3.7-flash",
    "gemini-3.6-flash",
    "gemini-flash-latest",
]


def api_key():
    k = os.environ.get("GEMINI_API_KEY") or os.environ.get("GOOGLE_GENERATIVE_AI_API_KEY")
    if not k:
        sys.exit("gemini_api: GEMINI_API_KEY / GOOGLE_GENERATIVE_AI_API_KEY not set")
    return k


def request(path, payload=None, timeout=120):
    key = api_key()
    url = BASE + path + ("&" if "?" in path else "?") + "key=" + key
    data = None if payload is None else json.dumps(payload).encode("utf-8")
    req = urllib.request.Request(url, data=data, headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return json.load(r)


def list_models():
    d = request("/models")
    for m in d.get("models", []):
        methods = ",".join(m.get("supportedGenerationMethods", []))
        print(f"{m.get('name')}\t{methods}")
    return 0


def generate_one(prompt, model, system, temperature, max_tokens, timeout):
    if not model.startswith("models/"):
        model = "models/" + model
    body = {"contents": [{"role": "user", "parts": [{"text": prompt}]}]}
    if system:
        body["systemInstruction"] = {"parts": [{"text": system}]}
    gen = {}
    if temperature is not None:
        gen["temperature"] = temperature
    if max_tokens is not None:
        gen["maxOutputTokens"] = max_tokens
    if gen:
        body["generationConfig"] = gen
    d = request(f"/{model}:generateContent", body, timeout=timeout)
    out = []
    for cand in d.get("candidates", []):
        for part in cand.get("content", {}).get("parts", []):
            if "text" in part:
                out.append(part["text"])
    if not out:
        raise RuntimeError("empty response: " + json.dumps(d)[:400])
    return "\n".join(out)


def generate(prompt, model, system=None, temperature=None, max_tokens=None, timeout=120):
    if model != "auto" and not model.startswith("models/"):
        model = "models/" + model
    candidates = FALLBACK_CHAIN if model == "auto" else [model]
    last_err = None
    for i, cand in enumerate(candidates):
        try:
            return generate_one(prompt, cand, system, temperature, max_tokens, timeout)
        except urllib.error.HTTPError as e:
            detail = e.read().decode("utf-8", "replace")[:300]
            last_err = f"HTTP {e.code} ({cand}): {detail}"
            if e.code in (404, 429, 500, 503):
                continue
            break
        except Exception as e:
            last_err = f"{type(e).__name__} ({cand}): {e}"
            continue
    sys.exit("gemini_api: all models failed; last=" + (last_err or "unknown"))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("prompt", nargs="?")
    ap.add_argument("--file")
    ap.add_argument("--model", default=DEFAULT_MODEL)
    ap.add_argument("--system")
    ap.add_argument("--temperature", type=float)
    ap.add_argument("--max-tokens", type=int)
    ap.add_argument("--timeout", type=int, default=120)
    ap.add_argument("--models", action="store_true")
    args = ap.parse_args()
    if args.models:
        return list_models()
    prompt = args.prompt
    if args.file:
        with open(args.file, "r", encoding="utf-8", errors="replace") as f:
            prompt = f.read()
    if not prompt:
        ap.error("prompt or --file required")
    print(generate(prompt, args.model, args.system, args.temperature, args.max_tokens, args.timeout))
    return 0


if __name__ == "__main__":
    sys.exit(main())
