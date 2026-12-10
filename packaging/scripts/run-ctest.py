#!/usr/bin/env python3
"""Run CTest with an unprivileged identity in root containers."""

import os
from pathlib import Path
import pwd
import subprocess
import sys
from tempfile import TemporaryDirectory


def _chown_tree(path: Path, uid: int, gid: int) -> None:
    os.chown(path, uid, gid)
    for root, dirs, files in os.walk(path):
        root_path = Path(root)
        for name in dirs:
            os.chown(root_path / name, uid, gid)
        for name in files:
            os.chown(root_path / name, uid, gid)


def main() -> int:
    if len(sys.argv) < 2:
        print("Usage: run-ctest.py <build-dir> [ctest-args...]", file=sys.stderr)
        return 2

    build_dir = Path(sys.argv[1]).resolve()
    extra_args = sys.argv[2:]
    command = ["ctest", "--test-dir", str(build_dir), *extra_args]

    if os.geteuid() != 0:
        return subprocess.call(command)

    nobody = pwd.getpwnam("nobody")
    uid, gid = nobody.pw_uid, nobody.pw_gid

    testing_dir = build_dir / "Testing"
    (testing_dir / "Temporary").mkdir(parents=True, exist_ok=True)
    _chown_tree(testing_dir, uid, gid)

    with TemporaryDirectory(prefix="ro-control-ctest-home-") as directory:
        home_dir = Path(directory)
        config_dir = home_dir / ".config"
        cache_dir = home_dir / ".cache"
        runtime_dir = home_dir / "runtime"
        for sub in (config_dir, cache_dir, runtime_dir):
            sub.mkdir(mode=0o700, parents=True, exist_ok=True)
        home_dir.chmod(0o700)
        _chown_tree(home_dir, uid, gid)

        env = os.environ.copy()
        env["HOME"] = str(home_dir)
        env["XDG_CONFIG_HOME"] = str(config_dir)
        env["XDG_CACHE_HOME"] = str(cache_dir)
        env["XDG_RUNTIME_DIR"] = str(runtime_dir)

        return subprocess.call(
            command,
            cwd=build_dir,
            env=env,
            user=uid,
            group=gid,
            extra_groups=[],
        )


if __name__ == "__main__":
    sys.exit(main())
