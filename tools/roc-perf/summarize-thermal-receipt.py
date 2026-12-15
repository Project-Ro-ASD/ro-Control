#!/usr/bin/env python3
"""Check daemon-produced generations without using client poll frequency."""

import argparse
import csv
import json
import statistics
from pathlib import Path


def check(path, start, end):
    lines = path.read_text().splitlines()
    header = next(i for i, line in enumerate(lines)
                  if line.startswith("thermal-receipt v1 "))
    finish = lines.index("thermal-receipt end", header + 1)
    metadata = dict(field.split("=") for field in lines[header].split()[2:])
    samples = [
        {key: int(value) for key, value in row.items()}
        for row in csv.DictReader(lines[header + 1:finish])
    ]
    count = int(metadata["records"])
    complete = (
        int(metadata["overflow"]) == 0
        and len(samples) == count == int(metadata["finalGeneration"])
        and all(row["generation"] == expected
                for expected, row in enumerate(samples, 1))
    )
    # Include the sample immediately outside each boundary when present, so
    # a gap straddling the measurement window is still visible.
    intervals = [
        (previous, current)
        for previous, current in zip(samples, samples[1:])
        if previous["capturedMs"] <= end and current["capturedMs"] >= start
    ]
    gaps = [current["capturedMs"] - previous["capturedMs"]
            for previous, current in intervals]
    observed = [row for row in samples if start <= row["capturedMs"] <= end]
    invalid = [row["generation"] for row in observed if not row["valid"]]
    violations = [
        {"intervalMs": gap, **current}
        for gap, (_, current) in zip(gaps, intervals) if gap > 375
    ]
    covered = bool(gaps) and gaps[0] >= 0 and (
        observed and observed[0]["capturedMs"] - start <= 375
        and end - observed[-1]["capturedMs"] <= 375
    )
    phases = {
        "queueWaitMs": [r["workerStartedMs"] - r["submittedMs"] for r in observed],
        "providerQueryMs": [r["queryMs"] for r in observed],
        "workerToDeliveryMs": [r["deliveryMs"] - r["capturedMs"] for r in observed],
        "deliveryToPublicationMs": [r["publishedMs"] - r["deliveryMs"] for r in observed],
        "workerToThermalHandlingMs": [r["thermalHandledMs"] - r["capturedMs"]
                                       for r in observed if r["thermalHandledMs"] >= 0],
        "timerDelayMs": [r["timerDelayMs"] for r in observed if r["timerDelayMs"] >= 0],
    }
    return {
        "status": ("BLOCKED" if not complete else "FAIL" if (
            not covered or violations or invalid or any(gap < 0 for gap in gaps)
        ) else "PASS"),
        "receipt": {key: int(value) for key, value in metadata.items()},
        "complete": complete,
        "generationsInWindow": len(observed),
        "maxIntervalMs": max(gaps, default=None),
        "medianIntervalMs": statistics.median(gaps) if gaps else None,
        "invalidGenerations": invalid,
        "staleGenerations": [row["generation"] for row in observed if row["stale"]],
        "maxByPhaseMs": {key: max(values, default=None) for key, values in phases.items()},
        "violations": violations,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("receipt", type=Path)
    parser.add_argument("start_ms", type=int)
    parser.add_argument("end_ms", type=int)
    args = parser.parse_args()
    if args.end_ms <= args.start_ms:
        parser.error("end_ms must follow start_ms")
    try:
        result = check(args.receipt, args.start_ms, args.end_ms)
    except (ValueError, IndexError, StopIteration, KeyError, OSError) as error:
        result = {"status": "BLOCKED", "error": f"Missing or invalid receipt: {error}"}
    print(json.dumps(result, indent=2))
    return {"PASS": 0, "FAIL": 1, "BLOCKED": 2}[result["status"]]


if __name__ == "__main__":
    raise SystemExit(main())
