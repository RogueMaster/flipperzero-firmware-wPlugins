#!/usr/bin/env python3
"""Antigravity CLI statusLine hook -> Flipper Zero telemetry cache.

Configure in ~/.gemini/antigravity-cli/settings.json:
{
  "statusLine": {
    "type": "command",
    "command": "python3 /path/to/statusline_hook.py",
    "stack_with_default": true
  }
}
"""

import json
import os
import pathlib
import sys


STATE_FILE = pathlib.Path.home() / ".gemini" / "antigravity-cli" / "flipper_state.txt"


def format_reset(seconds):
    if seconds is None:
        return ""
    try:
        sec = int(seconds)
    except (TypeError, ValueError):
        return ""
    if sec <= 0:
        return "now"
    hours, rem = divmod(sec, 3600)
    mins = rem // 60
    if hours > 0:
        return f"{hours}h{mins:02d}m" if mins else f"{hours}h"
    return f"{mins}m"


def short_model_name(raw_model):
    if isinstance(raw_model, dict):
        raw_model = (
            raw_model.get("display_name")
            or raw_model.get("name")
            or raw_model.get("id")
            or ""
        )
    name = str(raw_model or "").strip()
    for prefix in ("gemini-", "Gemini ", "models/"):
        if name.startswith(prefix):
            name = name[len(prefix) :]
    return name[:22] if name else "Antigravity"


def extract_effort(payload):
    model = payload.get("model")
    if isinstance(model, dict) and model.get("effort"):
        return str(model.get("effort")).strip()
    return str(payload.get("effort") or payload.get("thinking_level") or "").strip()


def extract_quota(quota_obj):
    if not isinstance(quota_obj, dict) or not quota_obj:
        return -1, ""
    best_pct = -1
    best_reset = ""
    for _bucket, info in quota_obj.items():
        if not isinstance(info, dict) or info.get("disabled"):
            continue
        frac = info.get("remaining_fraction")
        if frac is not None:
            try:
                pct = max(0, min(100, int(round(float(frac) * 100))))
                if best_pct == -1 or pct < best_pct:
                    best_pct = pct
                    best_reset = format_reset(info.get("reset_in_seconds"))
            except (TypeError, ValueError):
                pass
    return best_pct, best_reset


def extract_context(payload):
    for key_obj in ("context_window", "context"):
        ctx = payload.get(key_obj)
        if not isinstance(ctx, dict):
            continue
        for key in ("used_percentage", "percent", "used_fraction"):
            val = ctx.get(key)
            if val is not None:
                try:
                    fval = float(val)
                    if key == "used_fraction" and fval <= 1.0:
                        fval *= 100.0
                    return max(0, min(100, int(round(fval))))
                except (TypeError, ValueError):
                    pass
    return -1


def sanitize(val):
    return str(val or "").replace("|", "/").replace("\n", " ").replace("\r", "").strip()


def build_frame(payload):
    model = sanitize(short_model_name(payload.get("model")))
    effort = sanitize(extract_effort(payload))
    state = (
        "reviewing"
        if payload.get("tool_confirmation_pending")
        else sanitize(payload.get("agent_state") or "idle")
    )
    mode = sanitize(payload.get("cycle_mode") or "")
    quota_pct, reset_str = extract_quota(payload.get("quota"))
    ctx_pct = extract_context(payload)

    parts = ["AGY", f"m={model}", f"s={state}"]
    if effort:
        parts.append(f"e={effort}")
    if mode:
        parts.append(f"md={mode}")
    if quota_pct >= 0:
        parts.append(f"q={quota_pct}")
    if reset_str:
        parts.append(f"r={sanitize(reset_str)}")
    if ctx_pct >= 0:
        parts.append(f"c={ctx_pct}")

    return "|".join(parts)


def main():
    raw = sys.stdin.read().strip()
    if not raw:
        return
    try:
        payload = json.loads(raw)
    except json.JSONDecodeError:
        return

    frame = build_frame(payload)
    try:
        STATE_FILE.parent.mkdir(parents=True, exist_ok=True)
        tmp = STATE_FILE.with_suffix(".tmp")
        tmp.write_text(frame + "\n", encoding="utf-8")
        os.replace(tmp, STATE_FILE)
    except OSError:
        pass


if __name__ == "__main__":
    main()
