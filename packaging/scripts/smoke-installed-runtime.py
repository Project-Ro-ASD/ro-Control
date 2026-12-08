#!/usr/bin/env python3
"""Exercise the installed package, not the build tree, without hardware writes."""
import argparse
import ast
import json
import os
import pathlib
import subprocess
import time
import tempfile
import xml.etree.ElementTree as ET


def run(*args):
    return subprocess.check_output(args, text=True, timeout=60)


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--root', type=pathlib.Path, default=pathlib.Path('/'))
root = parser.parse_args().root
binary = str(root / 'usr/bin/ro-control')
helper = str(root / 'usr/libexec/ro-control-helper')

# Pure queries and no privileged driver/package modifications.
for command in ('status', 'diagnostics'):
    assert isinstance(json.loads(run(binary, command, '--json')), dict)
run(helper, 'dnf-version')
rejected = subprocess.run([helper, 'env', 'LANG=C', 'dnf', '--version'],
                          capture_output=True, text=True, timeout=60)
assert rejected.returncode == 64
policy = ET.parse(root / 'usr/share/polkit-1/actions/io.github.ProjectRoASD.rocontrol.policy')
action = policy.find("action[@id='io.github.ProjectRoASD.rocontrol.manage-drivers']")
assert action is not None
assert action.find("annotate[@key='org.freedesktop.policykit.exec.path']").text == '/usr/libexec/ro-control-helper'
assert action.find("annotate[@key='org.freedesktop.policykit.exec.allow_gui']") is None
bus_policy = ET.parse(root / 'usr/share/dbus-1/system.d/io.github.ProjectRoASD.rocontrol.conf')
assert bus_policy.find("policy[@user='root']/allow[@own='io.github.ProjectRoASD.rocontrol']") is not None
for scope, arguments in (('system', '--daemon --system'), ('user', '--session-bridge')):
    unit = (root / f'usr/lib/systemd/{scope}/ro-control.service').read_text()
    assert f'ExecStart=/usr/bin/ro-control {arguments}' in unit

# Exercise both exported interfaces on a private session bus.
with tempfile.TemporaryDirectory(prefix='ro-control-rpm-smoke-') as directory:
    path = pathlib.Path(directory)
    log_path = path / 'daemon.log'
    env = dict(os.environ, RO_CONTROL_POLICY_FILE=str(path / 'policy.conf'),
               RO_CONTROL_FAN_SYSFS_ROOT=str(path / 'hwmon'))
    with log_path.open('w') as log:
        daemon = subprocess.Popen([binary, '--daemon', '--session'],
                                  env=env, stdout=log, stderr=log)
        try:
            deadline = time.monotonic() + 30
            while True:
                result = subprocess.run([
                    'gdbus', 'call', '--session',
                    '--dest', 'io.github.ProjectRoASD.rocontrol',
                    '--object-path', '/io/github/ProjectRoASD/rocontrol',
                    '--method', 'io.github.ProjectRoASD.rocontrol.GetTelemetry',
                ], capture_output=True, text=True, timeout=5)
                if result.returncode == 0:
                    assert isinstance(json.loads(ast.literal_eval(result.stdout)[0]), dict)
                    break
                if daemon.poll() is not None or time.monotonic() > deadline:
                    raise RuntimeError(log_path.read_text())
                time.sleep(0.25)
            interfaces = run(
                'gdbus', 'introspect', '--session',
                '--dest', 'io.github.ProjectRoASD.rocontrol',
                '--object-path', '/io/github/ProjectRoASD/rocontrol')
            assert 'interface io.github.ProjectRoASD.rocontrol.Control1 ' in interfaces
        finally:
            daemon.terminate()
            daemon.wait(timeout=10)

print('Packaged CLI, helper, service and policy files, and both D-Bus interfaces passed')
