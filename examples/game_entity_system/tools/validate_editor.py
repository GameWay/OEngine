#!/usr/bin/env python3
"""Run the native Game Database / Search Everywhere probe in a fresh copy."""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile


def arguments() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", required=True, type=Path, help="Rebuilt OEngine editor executable")
    parser.add_argument("--work-dir", required=True, type=Path, help="Parent directory for a new unique run folder")
    parser.add_argument("--project", type=Path, help="Example project to copy; defaults to this script's parent project")
    return parser.parse_args()


def enable_probe(config: str) -> str:
    # The copied project runs this probe alone. Never change the source config.
    config = re.sub(r"(?ms)^\[editor_plugins\][ \t]*\r?\n.*?(?=^\[|\Z)", "", config)
    return config.rstrip() + '\n\n[editor_plugins]\nenabled=PackedStringArray("res://addons/entity_probe/plugin.cfg")\n'


def main() -> int:
    args = arguments()
    default_project = Path(__file__).resolve().parents[1]
    project = (args.project or default_project).resolve()
    engine = args.engine.resolve()
    work_base = args.work_dir.resolve()
    assets = default_project / "tests" / "editor_probe"
    if not engine.is_file():
        raise ValueError(f"Editor executable not found: {engine}")
    if not (project / "project.godot").is_file():
        raise ValueError(f"Project config not found: {project}")
    if work_base == project or project in work_base.parents:
        raise ValueError("--work-dir must be outside the source project to avoid recursive copying")
    for name in ("probe.gd", "plugin.cfg"):
        if not (assets / name).is_file():
            raise ValueError(f"Probe asset not found: {assets / name}")

    work_base.mkdir(parents=True, exist_ok=True)
    # mkdtemp creates a new unique directory; no existing project is overwritten
    # or deleted. Failed runs are preserved for inspection, like successful ones.
    run_dir = Path(tempfile.mkdtemp(prefix="entity-editor-", dir=work_base)).resolve()
    copy = run_dir / "project"
    shutil.copytree(
        project,
        copy,
        ignore=shutil.ignore_patterns(".godot", ".git", "tools", "editor_probe", "entity_probe", "probe_report.json", "probe_SIDE_EFFECT.txt"),
    )
    addon = copy / "addons" / "entity_probe"
    addon.mkdir(parents=True, exist_ok=False)
    for name in ("probe.gd", "plugin.cfg"):
        shutil.copyfile(assets / name, addon / name)
    if (assets / "probe.gd.uid").is_file():
        shutil.copyfile(assets / "probe.gd.uid", addon / "probe.gd.uid")
    config = copy / "project.godot"
    config.write_text(enable_probe(config.read_text(encoding="utf-8-sig")), encoding="utf-8")

    environment = os.environ.copy()
    for key, folder in (("APPDATA", "appdata"), ("LOCALAPPDATA", "localappdata")):
        destination = run_dir / folder
        destination.mkdir()
        environment[key] = str(destination)
    command = [str(engine), "--headless", "--editor", "--path", str(copy), "--log-file", str(run_dir / "editor.log")]
    print(f"Isolated editor probe: {run_dir}", flush=True)
    try:
        completed = subprocess.run(
            command, cwd=run_dir, env=environment,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            text=True, encoding="utf-8", errors="replace", timeout=120,
        )
    except subprocess.TimeoutExpired as error:
        output = error.stdout or ""
        if isinstance(output, bytes):
            output = output.decode("utf-8", errors="replace")
        (run_dir / "console.log").write_text(output, encoding="utf-8")
        print("FAIL: editor probe timed out after 120 seconds", file=sys.stderr)
        return 1
    (run_dir / "console.log").write_text(completed.stdout, encoding="utf-8")
    report_path = copy / "probe_report.json"
    if not report_path.is_file():
        print(f"FAIL: no probe_report.json; editor exit={completed.returncode}; see {run_dir}", file=sys.stderr)
        return 1
    report = json.loads(report_path.read_text(encoding="utf-8-sig"))
    checks = report.get("checks", [])
    valid_checks = isinstance(checks, list) and len(checks) >= 27 and all(isinstance(check, dict) and check.get("passed") is True for check in checks)
    passed = completed.returncode == 0 and report.get("passed") is True and not report.get("failures") and valid_checks
    summary = {
        "passed": passed,
        "editor_exit": completed.returncode,
        "checks": len(checks) if isinstance(checks, list) else 0,
        "failures": report.get("failures", []),
        "report": str(report_path),
        "run_dir": str(run_dir),
    }
    (run_dir / "summary.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(json.dumps(summary, indent=2))
    return 0 if passed else 1


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, json.JSONDecodeError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        raise SystemExit(1)
