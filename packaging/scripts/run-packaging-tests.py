#!/usr/bin/env python3
"""Run packaging tests with an unprivileged identity in root containers."""

import os
from pathlib import Path
import pwd
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory


def main():
    root = Path(__file__).resolve().parents[2]
    command = [sys.executable, "-B", "-m", "unittest", "discover",
               "-s", "packaging/tests", "-v"]
    if os.geteuid() != 0:
        return subprocess.call(command, cwd=root)

    nobody = pwd.getpwnam("nobody")
    with TemporaryDirectory(prefix="ro-control-packaging-") as directory:
        staging = Path(directory)
        staging.chmod(0o755)
        shutil.copytree(root / "packaging/tests", staging / "packaging/tests",
                        ignore=shutil.ignore_patterns("__pycache__"))
        for relative in ("data/helpers/ro-control-helper.sh.in",
                         "packaging/scripts/build-ro-repo-manifest.py"):
            target = staging / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(root / relative, target)
            target.chmod(0o644)
        return subprocess.call(command, cwd=staging, user=nobody.pw_uid,
                               group=nobody.pw_gid, extra_groups=[])


if __name__ == "__main__":
    sys.exit(main())
