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
activation = (root / 'usr/share/dbus-1/system-services/io.github.ProjectRoASD.rocontrol.service').read_text()
assert 'Name=io.github.ProjectRoASD.rocontrol' in activation
assert 'Exec=/bin/false' in activation
assert 'User=root' in activation
assert 'SystemdService=ro-control.service' in activation
for scope, arguments in (('system', '--daemon --system'), ('user', '--session-bridge')):
    unit = (root / f'usr/lib/systemd/{scope}/ro-control.service').read_text()
    assert f'ExecStart=/usr/bin/ro-control {arguments}' in unit

# Exercise both packaged service entrypoints (--daemon --system and --session-bridge)
# and both exported D-Bus interfaces on isolated private buses.
with tempfile.TemporaryDirectory(prefix='ro-control-rpm-smoke-') as directory:
    path = pathlib.Path(directory)
    bus_conf = path / 'system-bus.conf'
    bus_conf.write_text(
        f'<busconfig><listen>unix:tmpdir={path}</listen>'
        "<policy context='default'><allow send_destination='*'/>"
        "<allow receive_sender='*'/><allow own='*'/></policy></busconfig>"
    )
    system_bus = subprocess.Popen(
        ['dbus-daemon', '--nofork', '--print-address=1', f'--config-file={bus_conf}'],
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
    )
    try:
        system_address = system_bus.stdout.readline().strip()
        assert system_address, system_bus.stderr.read()
        log_path = path / 'daemon.log'
        bridge_log_path = path / 'bridge.log'
        env = dict(
            os.environ,
            DBUS_SYSTEM_BUS_ADDRESS=system_address,
            RO_CONTROL_POLICY_FILE=str(path / 'policy.conf'),
            RO_CONTROL_FAN_SYSFS_ROOT=str(path / 'hwmon'),
        )
        with log_path.open('w') as log, bridge_log_path.open('w') as bridge_log:
            daemon = subprocess.Popen([binary, '--daemon', '--system'],
                                      env=env, stdout=log, stderr=log)
            bridge = None
            try:
                deadline = time.monotonic() + 30
                while True:
                    result = subprocess.run([
                        'gdbus', 'call', '--address', system_address,
                        '--dest', 'io.github.ProjectRoASD.rocontrol',
                        '--object-path', '/io/github/ProjectRoASD/rocontrol',
                        '--method', 'io.github.ProjectRoASD.rocontrol.Control1.GetFanStatus',
                        '',
                    ], capture_output=True, text=True, timeout=5)
                    if result.returncode == 0:
                        payload = json.loads(ast.literal_eval(result.stdout)[0])
                        assert isinstance(payload, dict)
                        assert payload.get('ok') is False
                        assert payload.get('code') == 'unauthorized'
                        assert 'Polkit authority' in payload.get('message', '')
                        break
                    if daemon.poll() is not None or time.monotonic() > deadline:
                        raise RuntimeError(log_path.read_text())
                    time.sleep(0.25)

                legacy_denied = subprocess.run([
                    'gdbus', 'call', '--address', system_address,
                    '--dest', 'io.github.ProjectRoASD.rocontrol',
                    '--object-path', '/io/github/ProjectRoASD/rocontrol',
                    '--method', 'io.github.ProjectRoASD.rocontrol.GetTelemetry',
                ], capture_output=True, text=True, timeout=5)
                assert legacy_denied.returncode != 0
                assert 'AccessDenied' in legacy_denied.stderr

                interfaces = run(
                    'gdbus', 'introspect', '--address', system_address,
                    '--dest', 'io.github.ProjectRoASD.rocontrol',
                    '--object-path', '/io/github/ProjectRoASD/rocontrol')
                assert 'interface io.github.ProjectRoASD.rocontrol ' in interfaces
                assert 'interface io.github.ProjectRoASD.rocontrol.Control1 ' in interfaces

                bridge = subprocess.Popen([binary, '--session-bridge'],
                                          env=env, stdout=bridge_log, stderr=bridge_log)
                deadline = time.monotonic() + 30
                while True:
                    bridge_introspect = subprocess.run([
                        'gdbus', 'introspect', '--session',
                        '--dest', 'io.github.ProjectRoASD.rocontrol',
                        '--object-path', '/io/github/ProjectRoASD/rocontrol',
                    ], capture_output=True, text=True, timeout=5)
                    if (bridge_introspect.returncode == 0
                            and 'interface io.github.ProjectRoASD.rocontrol ' in bridge_introspect.stdout):
                        assert 'interface io.github.ProjectRoASD.rocontrol.Control1 ' not in bridge_introspect.stdout
                        break
                    if bridge.poll() is not None or time.monotonic() > deadline:
                        raise RuntimeError(bridge_log_path.read_text())
                    time.sleep(0.25)

                bridge_write = subprocess.run([
                    'gdbus', 'call', '--session',
                    '--dest', 'io.github.ProjectRoASD.rocontrol',
                    '--object-path', '/io/github/ProjectRoASD/rocontrol',
                    '--method', 'io.github.ProjectRoASD.rocontrol.SetFanMode',
                    'silent',
                ], capture_output=True, text=True, timeout=5)
                assert bridge_write.returncode != 0
                assert 'AccessDenied' in bridge_write.stderr
                assert 'Control1' in bridge_write.stderr
            finally:
                if bridge is not None and bridge.poll() is None:
                    bridge.terminate()
                    bridge.wait(timeout=10)
                if daemon.poll() is None:
                    daemon.terminate()
                    daemon.wait(timeout=10)
    finally:
        if system_bus.poll() is None:
            system_bus.terminate()
            system_bus.wait(timeout=10)

print('Packaged CLI, helper, service and policy files, and both D-Bus interfaces passed')
