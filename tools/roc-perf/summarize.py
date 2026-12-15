#!/usr/bin/env python3
"""Summarize process, route and dialog samples from roc-perf/run.py."""
from collections import defaultdict
import json
from math import ceil
from pathlib import Path
import re
from statistics import mean, median
import sys

EVENT = re.compile(r"^event=(\d+) route=(\S+)$")
TIMING = re.compile(r"^([a-z-]+)-us=(\d+)$")


def distribution(values):
    ordered = sorted(values)
    return {
        "n": len(ordered),
        "mean": round(mean(ordered), 3),
        "median": round(median(ordered), 3),
        "p95": ordered[ceil(0.95 * len(ordered)) - 1],
        "p99": ordered[ceil(0.99 * len(ordered)) - 1],
        "max": ordered[-1],
        "distribution": ordered,
    }


def samples(folder):
    series = defaultdict(list)
    for file in sorted(folder.glob("*.log")):
        variant, suite, _ = file.stem.split("-", maxsplit=2)
        event = ""
        seen = set()
        process_marks = {}
        for line in file.read_text().splitlines():
            if match := EVENT.fullmatch(line):
                route = match[2]
                temperature = "warm" if route in seen else "cold"
                event = route if route in {"dialog", "popup"} else f"{route}.{temperature}"
                seen.add(route)
            elif match := TIMING.fullmatch(line):
                metric, value = match.groups()
                if metric.endswith("process"):
                    group = "startup"
                    process_marks[metric] = int(value)
                else:
                    group = event
                if group:
                    series[f"{suite}.{variant}.{group}.{metric}.ms"].append(int(value) / 1000)
            elif match := re.match(r"^idle-cpu=([\d.]+) rss-kib=(\d+)", line):
                series[f"idle.{variant}.cpu-percent"].append(float(match[1]))
                series[f"idle.{variant}.rss-mib"].append(round(int(match[2]) / 1024, 3))
        for label, begin, end in (
            ("qt-application", "application-begin", "application-created"),
            ("backend-preparation", "application-created", "qml-engine-begin"),
            ("qml-engine", "qml-engine-begin", "qml-engine-created"),
            ("qml-context", "qml-engine-created", "qml-load-begin"),
            ("qml-load", "qml-load-begin", "qml-load-return"),
            ("post-load-swap", "qml-load-return", "first-frame"),
        ):
            first = process_marks.get(f"{begin}-process")
            last = process_marks.get(f"{end}-process")
            if first is not None and last is not None and last >= first:
                series[f"{suite}.{variant}.startup.{label}.ms"].append((last - first) / 1000)
    return series


if __name__ == "__main__":
    grouped = samples(Path(sys.argv[1]))
    print(json.dumps({key: distribution(grouped[key]) for key in sorted(grouped)}, indent=2))
