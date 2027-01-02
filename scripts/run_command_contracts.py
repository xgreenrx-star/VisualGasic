#!/usr/bin/env python3
"""Run documented VG command contracts, and report uncovered catalog entries."""

import argparse
from collections import Counter, defaultdict
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from build_command_reference import GD, parse_help_db


ROOT = Path(__file__).resolve().parents[1]
LABEL = r"[A-Za-z_][A-Za-z0-9 ._$()-]*/[a-z0-9][a-z0-9-]*"
SOURCE_LABEL = re.compile(rf'\b(?:Check\w*|Assert\w*)\s*\(\s*"({LABEL})"')
OUTCOME = re.compile(r"^(PASS|FAIL): ([^\r\n]+)$", re.MULTILINE)
RUNTIME_ERROR = re.compile(r"^[ \t]*(?:\[VG Runtime Error\b|SCRIPT ERROR:|ERROR:)", re.MULTILINE)
MODES = {"default": {}, "forced_ast": {"VG_FORCE_AST": "1"}, "vm": {"VG_JIT": "0"},
         "tier3_enabled": {"VG_JIT": "3"}}
# CLng documents this alias under its own entry rather than a separate help entry.
ALIASES = {"CLngLng": "CLng"}
# Commands in the programmer's and builtin references but missing from editor
# help. This is a curated supplement, not an inventory of all Godot methods.
MANUAL_COMMANDS = """
Array.Copy Array.Fill Array.RemoveAt Array.Transpose
Collection.Add Collection.Clear Collection.Item Collection.Remove
Contains Count DictClear Dictionary Dictionary.Item Flatten HasKey IndexOf
IsArray IsDict Keys Merge Pop Range Remove RemoveAt Repeat Reverse Slice Sort
Unique Values Zip
DateAdd DateDiff DatePart DateSerial DateValue Day Hour IsDate Minute Month
MonthName Second TimeSerial TimeValue Weekday WeekdayName Year
Atn BitNot Exp Log Max Min Sgn Tan
Asc AscW Chr ChrW InStrRev LTrim RTrim Space StrComp StrReverse
EOF FreeFile Get Input LOF Loc Put ReadAllText Write
""".split()


def inspect_output(expected, output, exit_code):
    actual = defaultdict(list)
    for outcome, detail in OUTCOME.findall(output):
        label = detail.split(":", 1)[0].strip()
        actual[label].append(outcome)
    missing = sorted(expected - actual.keys())
    failed = sorted(label for label in expected & actual.keys() if actual[label] != ["PASS"])
    unexpected = sorted(actual.keys() - expected)
    complete = output.splitlines().count("TEST_COMPLETE") == 1
    fixture_error = bool(exit_code or unexpected or not complete or RUNTIME_ERROR.search(output))
    ok = not (fixture_error or missing or failed)
    return {"ok": ok, "missing": missing, "failed": failed, "unexpected": unexpected,
            "exit_code": exit_code, "complete": complete, "fixture_error": fixture_error}


def discover(fixtures, inventory):
    contracts = {}
    found = set()
    for path in fixtures:
        labels = SOURCE_LABEL.findall(path.read_text(encoding="utf-8"))
        if not labels or len(labels) != len(set(labels)) or found.intersection(labels):
            raise ValueError(f"{path.name}: expected unique literal Command/case-id assertion labels")
        unknown = sorted({label.split("/", 1)[0].lower() for label in labels} - inventory.keys())
        if unknown:
            raise ValueError(f"{path.name}: unknown commands: {', '.join(unknown)}")
        contracts[path] = set(labels)
        found.update(labels)
    if not contracts:
        raise ValueError("No command contract fixtures selected.")
    return contracts


def canvas_coverage(path, modes, inventory):
    """Return (cases per command, failed commands) from a run_canvas_contracts.py report."""
    report = json.loads(path.read_text(encoding="utf-8"))
    missing_modes = sorted(set(modes) - set(report["modes"]))
    if missing_modes:
        raise ValueError(f"{path.name}: canvas report lacks modes: {', '.join(missing_modes)}")
    failed = {label for run in report["runs"] for label in run["failed"] + run["missing"]}
    if not failed and not all(run["ok"] for run in report["runs"]):
        failed = set(report["cases"])
    cases = Counter(label.split("/", 1)[0].lower() for label in report["cases"])
    bad = {label.split("/", 1)[0].lower() for label in failed}
    unknown = sorted(cases.keys() - inventory.keys())
    if unknown:
        raise ValueError(f"{path.name}: unknown commands: {', '.join(unknown)}")
    return cases, bad


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--godot", type=Path, default=os.environ.get(
        "GODOT", ROOT / "Godot_v4.6.1-stable_linux.x86_64"))
    parser.add_argument("--project", type=Path, default=ROOT / "test_proj")
    parser.add_argument("--filter", default="test_contract_*.vg")
    parser.add_argument("--modes", default=",".join(MODES))
    parser.add_argument("--report", type=Path)
    parser.add_argument("--canvas-report", type=Path,
                        help="Count rendered results from run_canvas_contracts.py --report.")
    parser.add_argument("--require-all", action="store_true", help="Also fail for unverified inventory entries.")
    args = parser.parse_args()
    modes = args.modes.split(",")
    if any(mode not in MODES for mode in modes) or len(modes) != len(set(modes)):
        parser.error(f"--modes must contain unique choices from {', '.join(MODES)}")
    if args.require_all and (set(modes) != MODES.keys() or args.filter != "test_contract_*.vg"):
        parser.error("--require-all requires the unfiltered fixture set and every mode")
    inventory = {row["keyword"].lower(): row["keyword"] for row in parse_help_db(GD.read_text(encoding="utf-8"))}
    if not inventory:
        parser.error("command help inventory is empty")
    for name in MANUAL_COMMANDS:
        inventory.setdefault(name.lower(), name)
    for name in ALIASES:
        inventory[name.lower()] = name
    project = args.project.resolve()
    try:
        contracts = discover(sorted((project / "test_suite").glob(args.filter)), inventory)
    except ValueError as exc:
        parser.error(str(exc))
    if not args.godot.is_file() or not os.access(args.godot, os.X_OK):
        parser.error(f"Godot executable not found: {args.godot}")

    counters = Counter()
    cases = defaultdict(list)
    results = []
    with tempfile.TemporaryDirectory(prefix="vg-command-contracts-") as data:
        for path, labels in contracts.items():
            for label in sorted(labels):
                cases[label.split("/", 1)[0].lower()].append(label)
            for mode in modes:
                env = {k: v for k, v in os.environ.items() if k not in ("VG_FORCE_AST", "VG_JIT")}
                env.update(MODES[mode])
                run_data = Path(data) / path.stem / mode
                run_data.mkdir(parents=True)
                env["XDG_DATA_HOME"] = str(run_data)
                env.pop("VG_EXPECT_USER_DATA_ROOT", None)
                if sys.platform.startswith("linux"):
                    env["VG_EXPECT_USER_DATA_ROOT"] = str(run_data)
                if os.name == "nt":
                    env["APPDATA"] = str(run_data)
                try:
                    run = subprocess.run([
                        str(args.godot.resolve()), "--headless", "--path", str(project),
                        "-s", "run_suite.gd", "--", "res://test_suite/" + path.name,
                    ], cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                        text=True, encoding="utf-8", errors="replace", timeout=30, check=False)
                    output, exit_code = run.stdout, run.returncode
                except subprocess.TimeoutExpired as exc:
                    output = (exc.stdout or b"").decode("utf-8", errors="replace")
                    exit_code = 124
                result = inspect_output(labels, output, exit_code)
                result.update(fixture=path.name, mode=mode)
                print(f"{'PASS' if result['ok'] else 'FAIL'} {path.name} ({mode}): {len(labels)} assertions")
                if not result["ok"]:
                    print(output.rstrip())
                    print(f"  Details: {result}")
                    result["output"] = output
                bad_labels = labels if result["fixture_error"] else result["failed"] + result["missing"]
                for name in {label.split("/", 1)[0].lower() for label in bad_labels}:
                    counters[name] += 1
                results.append(result)
    if args.canvas_report:
        try:
            canvas_cases, canvas_failed = canvas_coverage(args.canvas_report, modes, inventory)
        except (OSError, ValueError, KeyError) as exc:
            parser.error(f"invalid canvas report: {exc}")
        cases.update(canvas_cases)
        for name in canvas_failed:
            counters[name] += 1
    else:
        canvas_failed = set()
    rows = [
        {"command": display, "status": "failed" if counters[name] else "passed" if cases[name] else "unverified",
         "cases": cases[name], **({"alias_of": ALIASES[display]} if display in ALIASES else {})}
        for name, display in sorted(inventory.items())
    ]
    totals = Counter(row["status"] for row in rows)
    print(f"COMMAND CONTRACTS: {totals['passed']} verified, {totals['failed']} failed, "
          f"{totals['unverified']} unverified ({len(rows)} inventory entries; selected modes: {', '.join(modes)})")
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps({"modes": modes, "commands": rows, "runs": results}, indent=2) + "\n",
                               encoding="utf-8")
        print(f"Coverage report: {args.report}")
    return int(any(not run["ok"] for run in results) or bool(canvas_failed) or (args.require_all and totals["unverified"] > 0))


if __name__ == "__main__":
    raise SystemExit(main())
