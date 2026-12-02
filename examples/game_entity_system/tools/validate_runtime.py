#!/usr/bin/env python3
"""Validate the example and compare grouped versus separate entity scripts.

Uses only Python's standard library. Every invocation creates a new run directory;
existing projects, caches and reports are never deleted or overwritten.
"""

import argparse
import json
import os
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import sys
import time
import uuid


def positive(value):
    number = int(value)
    if number < 1:
        raise argparse.ArgumentTypeError("must be positive")
    return number


def safe_print(message):
    # Windows consoles can use cp1252 even when logs contain Cyrillic text.
    encoding = sys.stdout.encoding or "utf-8"
    print(str(message).encode(encoding, errors="backslashreplace").decode(encoding))


class Validation:
    def __init__(self, args):
        self.args = args
        self.root = args.work_dir.resolve() / (
            time.strftime("entity_validation_%Y%m%d_%H%M%S_") + uuid.uuid4().hex[:8])
        self.root.mkdir(parents=True)
        self.env = dict(os.environ)
        keys = ("APPDATA", "LOCALAPPDATA") if os.name == "nt" else (
            "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME")
        for key in keys:
            destination = self.root / key.lower()
            destination.mkdir()
            self.env[key] = str(destination)
        self.report = {
            "engine": str(args.engine.resolve()),
            "source_project": str(args.project.resolve()),
            "host": {"platform": platform.platform(), "machine": platform.machine(),
                     "processor": platform.processor(), "logical_cpus": os.cpu_count()},
            "parameters": {"runs": args.runs, "count": args.count,
                           "group_size": args.group_size},
            "operations": [],
            "limitations": [
                "Fresh import is a fresh project cache, not a cold OS disk cache.",
                "Runtime repetitions use separate processes and warmed OS caches.",
                "static_memory_delta is Godot-tracked memory, not process RSS.",
                "This benchmark does not measure FPS or Game Database indexing.",
                "Export template version is recorded; matching source is not assumed.",
            ],
        }

    def run(self, args, name, executable=None, timeout=None):
        command = [str(executable or self.args.engine), "--headless", *map(str, args)]
        started = time.perf_counter()
        result = subprocess.run(command, capture_output=True, text=True,
                                encoding="utf-8", errors="replace", env=self.env,
                                timeout=timeout or self.args.timeout)
        elapsed = time.perf_counter() - started
        output = result.stdout + result.stderr
        (self.root / (name + ".log")).write_text(output, encoding="utf-8")
        self.report["operations"].append({"name": name, "exit_code": result.returncode,
                                          "wall_s": elapsed, "command": command})
        if result.returncode or "SCRIPT ERROR:" in output or "\nERROR:" in output:
            raise RuntimeError(f"{name}: exit {result.returncode}; see {name}.log")
        return elapsed, output

    def validate_example(self):
        project = self.root / "example_project"
        shutil.copytree(self.args.project, project,
                        ignore=shutil.ignore_patterns(".godot", ".git", "tools"))
        self.run(["--path", project, "--editor", "--import"], "example_import")
        for script, marker in (("smoke", "STAGE1_SMOKE:"), ("runtime", "STAGE2_RUNTIME:")):
            _, output = self.run(["--path", project, "--script", f"res://tests/{script}.gd"], script)
            if marker not in output or "0 failures" not in output:
                raise RuntimeError(f"Missing successful {script} test summary")
        _, output = self.run(["--path", project], "example_main")
        if "restored durability: 0.75" not in output:
            raise RuntimeError("Main example did not complete JSON restoration")
        self.report["runtime"] = {"passed": True}
        return project

    def export_example(self, project):
        if self.args.release_template is None:
            return
        if os.name != "nt":
            raise RuntimeError("Optional release export currently supports Windows hosts only")
        template = self.args.release_template.resolve()
        preset = ('[preset.0]\nname="Validation Windows"\nplatform="Windows Desktop"\n'
                  'runnable=true\nexport_filter="all_resources"\ninclude_filter=""\n'
                  'exclude_filter="tests/*,tools/*"\nexport_path=""\n\n[preset.0.options]\n'
                  'custom_template/release=' + json.dumps(template.as_posix(), ensure_ascii=False) +
                  '\nbinary_format/embed_pck=true\ncodesign/enable=false\n'
                  'application/modify_resources=false\n')
        (project / "export_presets.cfg").write_text(preset, encoding="utf-8")
        executable = self.root / "game_entity_example.exe"
        self.run(["--path", project, "--export-release", "Validation Windows", executable],
                 "export_build")
        _, output = self.run([], "export_run", executable=executable, timeout=45)
        if "restored durability: 0.75" not in output:
            raise RuntimeError("Release export did not complete JSON restoration")
        self.report["runtime_export"] = {
            "exit_code": 0, "template": str(template),
            "version_banner": next((line for line in output.splitlines()
                                    if line.startswith("Godot Engine")), "unknown"),
            "executable_bytes": executable.stat().st_size,
        }

    def generate_project(self, mode):
        project = self.root / ("benchmark_" + mode)
        content = project / "content"
        content.mkdir(parents=True)
        (project / "project.godot").write_text(
            'config_version=5\n[application]\nconfig/name="Entity benchmark"\n', encoding="utf-8")
        (project / "base.gd").write_text(
            'extends RefCounted\nvar id: StringName\nvar display_name: String\n'
            'var damage: int\nvar price: int\nvar weight: float\n', encoding="utf-8")
        grouped = {}
        for index in range(self.args.count):
            body = ('func _init() -> void:\n'
                    f'    id = &"item.bench_{index:04d}"\n'
                    f'    display_name = "Sword {index}"\n'
                    f'    damage = {index % 100}\n    price = 100\n    weight = 2.5\n')
            if mode == "separate":
                (content / f"item_{index:04d}.gd").write_text(
                    'extends "res://base.gd"\n' + body, encoding="utf-8")
            else:
                grouped.setdefault(index // self.args.group_size, []).append(
                    f'class Item{index:04d} extends "res://base.gd":\n' +
                    "".join("    " + line + "\n" for line in body.splitlines()))
        for group, definitions in grouped.items():
            (content / f"group_{group:02d}.gd").write_text(
                "extends RefCounted\n\n" + "\n".join(definitions), encoding="utf-8")
        group_count = (self.args.count + self.args.group_size - 1) // self.args.group_size
        loader = (f'for i in {self.args.count}:\n'
                  '        scripts.append(load("res://content/item_%04d.gd" % i))'
                  if mode == "separate" else
                  f'for i in {group_count}:\n'
                  '        scripts.append(load("res://content/group_%02d.gd" % i))')
        constructor = ('scripts[i].new()' if mode == "separate" else
                       'scripts[i / %d].get("Item%%04d" %% i).new()' % self.args.group_size)
        runner = """extends SceneTree
func _initialize() -> void:
    var before := OS.get_static_memory_usage()
    var started := Time.get_ticks_usec()
    var scripts: Array = []
    %s
    var loaded := Time.get_ticks_usec()
    var catalog: Dictionary = {}
    for i in %d:
        var desc = %s
        catalog[desc.id] = desc
    var initialized := Time.get_ticks_usec()
    print("BENCH_JSON:", JSON.stringify({"count": catalog.size(), "load_us": loaded - started, "initialize_us": initialized - loaded, "static_memory_delta": OS.get_static_memory_usage() - before}))
    quit(0 if catalog.size() == %d else 1)
""" % (loader, self.args.count, constructor, self.args.count)
        (project / "run.gd").write_text(runner, encoding="utf-8")
        return project

    def benchmark(self):
        results = {}
        for mode in ("separate", "grouped"):
            project = self.generate_project(mode)
            import_s, _ = self.run(["--path", project, "--editor", "--import"], mode + "_import")
            samples = []
            for repeat in range(self.args.runs):
                wall_s, output = self.run(["--path", project, "--script", "res://run.gd"],
                                          f"{mode}_{repeat}")
                lines = [line for line in output.splitlines() if line.startswith("BENCH_JSON:")]
                if len(lines) != 1:
                    raise RuntimeError(f"{mode}: expected one benchmark result")
                sample = json.loads(lines[0].split(":", 1)[1])
                if sample["count"] != self.args.count:
                    raise RuntimeError(f"{mode}: unexpected catalog count")
                sample["wall_s"] = wall_s
                samples.append(sample)
            metrics = ("wall_s", "load_us", "initialize_us", "static_memory_delta")
            results[mode] = {
                "content_scripts": len(list((project / "content").glob("*.gd"))),
                "content_uids": len(list((project / "content").glob("*.gd.uid"))),
                "fresh_import_s": import_s, "samples": samples,
                "summary": {metric: {"median": statistics.median(s[metric] for s in samples),
                                      "min": min(s[metric] for s in samples),
                                      "max": max(s[metric] for s in samples)} for metric in metrics},
            }
        self.report["benchmark"] = results

    def save(self):
        target = self.root / "runtime_validation.json"
        target.write_text(json.dumps(self.report, ensure_ascii=False, indent=2), encoding="utf-8")
        safe_print("Saved " + str(target))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, required=True, help="OEngine editor executable")
    parser.add_argument("--work-dir", type=Path, required=True, help="Parent for new isolated run directories")
    parser.add_argument("--runs", type=positive, default=3)
    parser.add_argument("--count", type=positive, default=1000)
    parser.add_argument("--group-size", type=positive, default=50)
    parser.add_argument("--timeout", type=positive, default=180)
    parser.add_argument("--project", type=Path, default=Path(__file__).resolve().parent.parent)
    parser.add_argument("--release-template", type=Path, help="Optional Windows release template to export and run")
    args = parser.parse_args()
    args.engine = args.engine.resolve()
    args.project = args.project.resolve()
    args.work_dir = args.work_dir.resolve()
    if args.work_dir == args.project or args.project in args.work_dir.parents:
        parser.error("--work-dir must be outside the source project to avoid recursive copying")
    if not args.engine.is_file() or not (args.project / "project.godot").is_file():
        parser.error("engine and example project must exist")
    if args.release_template is not None and not args.release_template.is_file():
        parser.error("release template must exist")
    validation = Validation(args)
    try:
        _, version = validation.run(["--version"], "engine_version")
        validation.report["engine_version"] = version.strip()
        project = validation.validate_example()
        validation.export_example(project)
        validation.benchmark()
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        validation.report["error"] = str(error)
        validation.save()
        safe_print("Validation failed: " + str(error))
        return 1
    validation.save()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
