#!/usr/bin/env python3
"""Read-only upstream VanaCore compatibility, divergence, and conflict analyzer."""
from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PINNED_HISTORICAL_BASELINE = "04545ec52120c2df527ac3c0c4ab32392cfc10c5"
PINNED_CURRENT_UPSTREAM = "e5ff4dd5027832823502f2cdf2c2dcda6b3db739"
HIGH_RISK_PATHS = (
    "src/gfx/",
    "src/dlss/",
    "src/core/sigs.cpp",
    "src/core/input.cpp",
    "src/core/loader.cpp",
    "src/core/registry.cpp",
    "src/launcher/main.cpp",
    "src/launcher/login.",
    "src/shared/vanacore/tls",
    "LICENSING.md",
    "THIRD_PARTY_NOTICES.md",
    "src/shared/vanacore/plugin_api.h",
    "addons/vanacore/libs/gamedata/",
)


def run_git(args: list[str], check: bool = True) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        ["git", *args],
        cwd=ROOT,
        text=True,
        capture_output=True,
        check=check,
    )


def resolve_ref(ref: str) -> str | None:
    res = run_git(["rev-parse", "--verify", f"{ref}^{{commit}}"], check=False)
    return res.stdout.strip() if res.returncode == 0 else None


def semver_key(tag: str) -> tuple[int, ...]:
    m = re.match(r"^v?(\d+)\.(\d+)\.(\d+)(?:\D+(\d+))?$", tag)
    if not m:
        return (0,)
    return tuple(int(x or 0) for x in m.groups())


def latest_upstream_release_tag() -> tuple[str | None, str | None]:
    # Discover upstream v* tags fetched locally (filtering out Soulspire experimental tags)
    res = run_git(["tag", "-l", "v*"], check=False)
    if res.returncode != 0:
        return None, None
    upstream_tags = [
        t.strip()
        for t in res.stdout.splitlines()
        if t.strip() and "soulspire" not in t.lower()
    ]
    if not upstream_tags:
        return None, None
    best = max(upstream_tags, key=semver_key)
    return best, resolve_ref(best)


def diff_numstat(rev_a: str, rev_b: str, pathspec: list[str] | None = None) -> dict[str, int]:
    cmd = ["diff", "--numstat", f"{rev_a}..{rev_b}"]
    if pathspec:
        cmd.extend(["--", *pathspec])
    out = run_git(cmd).stdout
    files = 0
    added = 0
    deleted = 0
    for line in out.splitlines():
        parts = line.split("\t", 2)
        if len(parts) != 3:
            continue
        files += 1
        a, d, _ = parts
        if a.isdigit():
            added += int(a)
        if d.isdigit():
            deleted += int(d)
    return {"files": files, "insertions": added, "deletions": deleted}


def diff_file_list(rev_a: str, rev_b: str, pathspec: str | None = None) -> list[str]:
    cmd = ["diff", "--name-only", f"{rev_a}..{rev_b}"]
    if pathspec:
        cmd.extend(["--", pathspec])
    out = run_git(cmd).stdout
    return [line.strip() for line in out.splitlines() if line.strip()]


def preview_merge_conflicts(head_ref: str, target_ref: str) -> list[str]:
    # git merge-tree --write-tree prints conflicts cleanly without altering the working tree.
    res = run_git(["merge-tree", "--write-tree", "--name-only", head_ref, target_ref], check=False)
    if res.returncode == 0:
        return []
    conflicts: list[str] = []
    for line in res.stdout.splitlines():
        if line.startswith("CONFLICT ") or "\t" in line:
            conflicts.append(line.strip())
    return conflicts or [l.strip() for l in res.stdout.splitlines()[1:] if l.strip()]


def soulspire_dir_stats() -> dict[str, int]:
    base = ROOT / "src/core/soulspire"
    if not base.is_dir():
        return {"files": 0, "lines": 0}
    files = sorted(p for p in base.rglob("*") if p.is_file())
    total_lines = 0
    for p in files:
        total_lines += len(p.read_text(encoding="utf-8", errors="replace").splitlines())
    return {"files": len(files), "lines": total_lines}


def run_hygiene_check() -> tuple[bool, str]:
    hygiene = ROOT / "tools/verify_soulspire_hygiene.py"
    if not hygiene.is_file():
        return False, "tools/verify_soulspire_hygiene.py missing"
    res = subprocess.run([sys.executable, str(hygiene)], cwd=ROOT, text=True, capture_output=True)
    output = (res.stdout + "\n" + res.stderr).strip()
    return res.returncode == 0, output


def analyze(target_ref: str, fetch: bool) -> dict[str, object]:
    if fetch:
        run_git(["fetch", "upstream", "--tags", "--prune"], check=False)

    head_sha = resolve_ref("HEAD")
    target_sha = resolve_ref(target_ref)
    if not head_sha:
        raise RuntimeError("Could not resolve HEAD")
    if not target_sha:
        raise RuntimeError(f"Could not resolve target ref: {target_ref}")

    branch = run_git(["rev-parse", "--abbrev-ref", "HEAD"]).stdout.strip()
    latest_tag, latest_tag_sha = latest_upstream_release_tag()
    merge_base = run_git(["merge-base", head_sha, target_sha]).stdout.strip()
    is_merged = merge_base == target_sha

    ahead_of_target_commits = int(run_git(["rev-list", "--count", f"{target_sha}..{head_sha}"]).stdout.strip())
    behind_target_commits = int(run_git(["rev-list", "--count", f"{head_sha}..{target_sha}"]).stdout.strip())

    # Compare against target release commit directly (shows remaining divergence)
    div_vs_target = diff_numstat(target_sha, head_sha)
    core_files_vs_target = diff_file_list(target_sha, head_sha, "src/core/")
    non_soul_core_vs_target = [
        f for f in core_files_vs_target
        if not f.startswith("src/core/soulspire/") and not f.startswith("src/core/test/")
    ]
    gfx_dlss_vs_target = diff_numstat(target_sha, head_sha, ["src/gfx/", "src/dlss/"])

    # Upstream delta since merge-base (or since historical baseline when already merged)
    base_for_upstream = merge_base if not is_merged else PINNED_HISTORICAL_BASELINE
    upstream_commits = int(run_git(["rev-list", "--count", f"{base_for_upstream}..{target_sha}"]).stdout.strip())
    upstream_changed = diff_file_list(base_for_upstream, target_sha)
    high_risk_touched = [f for f in upstream_changed if any(f.startswith(p) for p in HIGH_RISK_PATHS)]

    conflicts = [] if is_merged else preview_merge_conflicts("HEAD", target_sha)
    hygiene_ok, hygiene_msg = run_hygiene_check()

    return {
        "branch": branch,
        "head_commit": head_sha,
        "target_ref": target_ref,
        "target_commit": target_sha,
        "pinned_historical_baseline": PINNED_HISTORICAL_BASELINE,
        "pinned_current_upstream": PINNED_CURRENT_UPSTREAM,
        "latest_local_upstream_tag": latest_tag,
        "latest_local_upstream_tag_commit": latest_tag_sha,
        "already_merged": is_merged,
        "merge_base": merge_base,
        "commits_ahead_of_target": ahead_of_target_commits,
        "commits_behind_target": behind_target_commits,
        "upstream_delta_from": base_for_upstream,
        "upstream_commits": upstream_commits,
        "upstream_files_changed": len(upstream_changed),
        "high_risk_upstream_files": high_risk_touched,
        "divergence_vs_target": div_vs_target,
        "core_files_changed_vs_target": len(core_files_vs_target),
        "non_soulspire_core_files_vs_target": non_soul_core_vs_target,
        "gfx_dlss_divergence_vs_target": gfx_dlss_vs_target,
        "soulspire_module": soulspire_dir_stats(),
        "predicted_merge_conflicts": conflicts,
        "hygiene_ok": hygiene_ok,
        "hygiene_output": hygiene_msg,
    }


def render_markdown(report: dict[str, object]) -> str:
    div = report["divergence_vs_target"]
    gfx = report["gfx_dlss_divergence_vs_target"]
    ss = report["soulspire_module"]
    lines = [
        f"# SoulspireXI Upstream Compatibility Report (`{report['target_ref']}`)",
        "",
        f"- **Current branch / HEAD:** `{report['branch']}` (`{report['head_commit']}`)",
        f"- **Target upstream ref:** `{report['target_ref']}` (`{report['target_commit']}`)",
        f"- **Latest local upstream release tag:** `{report['latest_local_upstream_tag']}` (`{report['latest_local_upstream_tag_commit']}`)",
        f"- **Already merged into HEAD:** `{report['already_merged']}` (`merge-base`: `{report['merge_base']}`)",
        f"- **Commits ahead / behind target:** `{report['commits_ahead_of_target']}` ahead, `{report['commits_behind_target']}` behind",
        f"- **Upstream delta (`{report['upstream_delta_from'][:8]}..{str(report['target_commit'])[:8]}`):** `{report['upstream_commits']}` commits, `{report['upstream_files_changed']}` files",
        f"- **Remaining divergence (`target..HEAD`):** `{div['files']}` files (`+{div['insertions']}/-{div['deletions']}`)",
        f"- **`src/core/` divergence (`target..HEAD`):** `{report['core_files_changed_vs_target']}` files (`{len(report['non_soulspire_core_files_vs_target'])}` outside `soulspire/` & `test/`)",
        f"- **`src/core/soulspire/` size:** `{ss['files']}` files, `{ss['lines']}` lines",
        f"- **`src/gfx/` & `src/dlss/` divergence vs target:** `{gfx['files']}` files (`+{gfx['insertions']}/-{gfx['deletions']}`)",
        f"- **Hygiene check (`verify_soulspire_hygiene.py`):** `{'PASS' if report['hygiene_ok'] else 'FAIL'}` ({report['hygiene_output']})",
        f"- **Predicted merge conflicts:** `{len(report['predicted_merge_conflicts'])}`",
    ]
    if report["predicted_merge_conflicts"]:
        lines.append("")
        lines.append("## Conflict Preview")
        for c in report["predicted_merge_conflicts"][:40]:
            lines.append(f"- `{c}`")
    if report["non_soulspire_core_files_vs_target"]:
        lines.append("")
        lines.append("## Modified Core Files Outside `src/core/soulspire/` and `src/core/test/`")
        for f in report["non_soulspire_core_files_vs_target"]:
            lines.append(f"- `{f}`")
    if report["high_risk_upstream_files"]:
        lines.append("")
        lines.append(f"## High-Risk Upstream Files Touched ({len(report['high_risk_upstream_files'])})")
        for f in report["high_risk_upstream_files"][:40]:
            lines.append(f"- `{f}`")
        if len(report["high_risk_upstream_files"]) > 40:
            lines.append(f"- ... and {len(report['high_risk_upstream_files']) - 40} more")
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description="Read-only upstream VanaCore compatibility checker.")
    parser.add_argument("--target", default="v0.9.57", help="Upstream tag/commit/ref to analyze (default: v0.9.57)")
    parser.add_argument("--fetch", action="store_true", help="Run 'git fetch upstream --tags --prune' first")
    parser.add_argument("--json", action="store_true", help="Output JSON report instead of Markdown")
    parser.add_argument("--strict", action="store_true", help="Exit non-zero if hygiene fails or conflicts are predicted")
    args = parser.parse_args()

    try:
        report = analyze(args.target, args.fetch)
    except RuntimeError as exc:
        print(f"[ERROR] {exc}", file=sys.stderr)
        return 2

    if args.json:
        print(json.dumps(report, indent=2))
    else:
        print(render_markdown(report))

    if args.strict and (not report["hygiene_ok"] or report["predicted_merge_conflicts"]):
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
