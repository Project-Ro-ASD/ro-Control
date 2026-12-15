"""Smoke-check the staged read-only preview binary."""
import json
import subprocess
import sys

binary = sys.argv[1]
snapshot = json.loads(subprocess.check_output([binary, "--snapshot"], text=True))
assert snapshot["architecture"]
assert snapshot["logicalProcessors"] > 0
assert snapshot["memory"]["totalKiB"] > 0
assert isinstance(snapshot["graphics"], list)

for command in (
    ("--daemon", "--system"),
    ("--session-bridge",),
    ("--install-driver",),
    ("--fan-mode", "manual"),
    ("--set-power-profile", "performance"),
    ("--snapshot", "--daemon"),
    ("manual",),
):
    result = subprocess.run([binary, *command], capture_output=True, timeout=5)
    assert result.returncode == 2, (command, result.returncode)
    assert not result.stdout, command
