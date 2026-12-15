#!/usr/bin/env python3
"""Run paired GUI observations on a warm file cache without desktop services."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import time


def observe(binary, log_path, probe, cpus, options, timeout):
    with tempfile.TemporaryDirectory(prefix="roc-perf-") as scratch:
        env = dict(os.environ)
        env.update(
            LANG="C.UTF-8",
            LC_ALL="C.UTF-8",
            QT_QPA_PLATFORM="offscreen",
            QT_QUICK_BACKEND="software",
            QT_QUICK_CONTROLS_STYLE="Basic",
            QT_SCALE_FACTOR="1",
            RO_CONTROL_DISABLE_SYSTEM_FWUPD="1",
            DBUS_SYSTEM_BUS_ADDRESS=f"unix:path={scratch}/no-system",
            DBUS_SESSION_BUS_ADDRESS=f"unix:path={scratch}/no-session",
            LD_PRELOAD=str(probe),
        )
        env.update(options)
        for name in ("CONFIG_HOME", "CACHE_HOME", "STATE_HOME", "RUNTIME_DIR"):
            path = Path(scratch, name)
            path.mkdir(0o700)
            env[f"XDG_{name}"] = str(path)
        with log_path.open("w") as log:
            env["ROC_PROCESS_START_NS"] = str(time.monotonic_ns())
            print(f"process-origin-monotonic-ns={env['ROC_PROCESS_START_NS']}",
                  file=log, flush=True)
            subprocess.run(
                ["taskset", "-c", cpus, str(binary)],
                env=env,
                stdout=log,
                stderr=subprocess.STDOUT,
                timeout=timeout,
                check=True,
            )
    print(log_path.name, flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("probe", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--third", type=Path, help="interleave a third binary")
    parser.add_argument("--fourth", type=Path, help="interleave a fourth binary")
    parser.add_argument("--inventory-timing", action="store_true")
    parser.add_argument("--cpus", default="2-3")
    parser.add_argument("--pairs", type=int, default=10)
    parser.add_argument("--soak-seconds", type=int)
    parser.add_argument("--hidden-cycle", action="store_true")
    parser.add_argument("--startup-only", action="store_true")
    args = parser.parse_args()

    binaries = (("reference", args.reference.resolve()),
                ("candidate", args.candidate.resolve()))
    if args.third:
        binaries += (("third", args.third.resolve()),)
    if args.fourth:
        binaries += (("fourth", args.fourth.resolve()),)
    args.out.mkdir(parents=True, exist_ok=True)
    with (args.out / "binaries.sha256").open("w") as manifest:
        for variant, binary in binaries:
            digest = hashlib.sha256(binary.read_bytes()).hexdigest()
            print(digest, variant, binary, file=manifest)

    if args.soak_seconds:
        if args.soak_seconds < 20:
            parser.error("--soak-seconds must be at least 20")
        settings = {"ROC_TELEMETRY_SECONDS": str(args.soak_seconds),
                    "ROC_SOAK_ROUTES": "1"}
        if args.hidden_cycle:
            settings["ROC_HIDDEN_CYCLE"] = "1"
        observe(binaries[1][1], args.out / "candidate-soak.log", args.probe.resolve(),
                args.cpus, settings,
                args.soak_seconds + 45)
        return

    cases = (
        ("route", args.pairs, {"ROC_PERF_PAIRED": "1"}),
        ("reduced", 2, {"ROC_PERF_PAIRED": "1", "CAP_REDUCED": "1"}),
        ("idle", 3, {"CAP_BENCHMARK": "1"}),
        ("telemetry", 1, {"ROC_TELEMETRY_SECONDS": "20"}),
    )
    if args.startup_only:
        cases = (("phases", args.pairs, {"ROC_STARTUP_ONLY": "1"}),)
    for case, pairs, options in cases:
        if args.inventory_timing:
            options["QT_LOGGING_RULES"] = "rocontrol.inventory.timing.debug=true"
            options["QT_FORCE_STDERR_LOGGING"] = "1"
            options["QT_MESSAGE_PATTERN"] = "%{time process} %{category}: %{message}"
        for index in range(pairs):
            if len(binaries) == 2:
                order = binaries if index % 2 == 0 else reversed(binaries)
            else:
                offset = index % len(binaries)
                order = binaries[offset:] + binaries[:offset]
                if index // len(binaries) % 2:
                    order = reversed(order)
            for variant, binary in order:
                observe(binary, args.out / f"{variant}-{case}-{index}.log",
                        args.probe.resolve(), args.cpus, options, 45)


if __name__ == "__main__":
    main()
