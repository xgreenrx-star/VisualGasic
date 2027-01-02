#!/usr/bin/env python3
"""Offline rendered VG contracts; run under Xvfb with software OpenGL."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

from run_command_contracts import GD, MODES, ROOT, discover, inspect_output, parse_help_db


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--godot", type=Path, default=ROOT / "Godot_v4.6.1-stable_linux.x86_64")
    parser.add_argument("--project", type=Path, default=ROOT / "test_proj")
    parser.add_argument("--filter", default="test_fixture_*.vg")
    parser.add_argument("--report", type=Path)
    parser.add_argument("--capture-dir", type=Path)
    args = parser.parse_args()
    inventory = {row["keyword"].lower(): row["keyword"]
                 for row in parse_help_db(GD.read_text(encoding="utf-8"))}
    try:
        contracts = discover(sorted((args.project / "test_suite").glob(args.filter)), inventory)
    except ValueError as exc:
        parser.error(str(exc))
    if not args.godot.is_file() or not os.access(args.godot, os.X_OK):
        parser.error(f"Godot executable not found: {args.godot}")
    results = []
    with tempfile.TemporaryDirectory(prefix="vg-canvas-contracts-") as data:
        for fixture, labels in contracts.items():
            for mode, settings in MODES.items():
                env = {key: value for key, value in os.environ.items()
                       if key not in ("VG_FORCE_AST", "VG_JIT")}
                env.update(settings)
                env["LIBGL_ALWAYS_SOFTWARE"] = "1"
                run_data = Path(data) / fixture.stem / mode
                run_data.mkdir(parents=True)
                env["XDG_DATA_HOME"] = str(run_data)
                env.pop("VG_EXPECT_USER_DATA_ROOT", None)
                if os.name == "nt":
                    env["APPDATA"] = str(run_data)
                captures = []
                if args.capture_dir:
                    directory = args.capture_dir.resolve() / fixture.stem / mode
                    directory.mkdir(parents=True, exist_ok=True)
                    captures = [str(directory)]
                try:
                    run = subprocess.run([
                        str(args.godot.resolve()), "--path", str(args.project.resolve()),
                        "--rendering-method", "gl_compatibility", "--audio-driver", "Dummy",
                        "-s", "run_canvas_contracts.gd", "--",
                        "res://test_suite/" + fixture.name, *captures,
                    ], cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                        text=True, encoding="utf-8", errors="replace", timeout=30, check=False)
                    output, exit_code = run.stdout, run.returncode
                except subprocess.TimeoutExpired as exc:
                    output = (exc.stdout or b"").decode("utf-8", errors="replace")
                    exit_code = 124
                result = inspect_output(labels, output, exit_code)
                result.update(fixture=fixture.name, mode=mode, output=output)
                results.append(result)
                print(f"{'PASS' if result['ok'] else 'FAIL'} {fixture.name} ({mode}): {len(labels)} assertions")
                if not result["ok"]:
                    print(output.rstrip())
                    print(f"  Details: {result}")
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps({
            "modes": list(MODES), "renderer": "software gl_compatibility",
            "cases": sorted({label for labels in contracts.values() for label in labels}),
            "runs": results,
        }, indent=2) + "\n", encoding="utf-8")
    return int(any(not result["ok"] for result in results))


if __name__ == "__main__":
    raise SystemExit(main())
