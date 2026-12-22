"""Exercise ro-control-helper's action boundary without privileges or system writes."""
import fcntl
import os
import pathlib
import shutil
import stat
import subprocess
import tempfile
import unittest

HELPER = pathlib.Path(__file__).parents[2] / 'data/helpers/ro-control-helper.sh.in'


class HelperSecurityTests(unittest.TestCase):
    def setUp(self):
        self.assertNotEqual(os.geteuid(), 0, "Run via packaging/scripts/run-packaging-tests.py")
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = pathlib.Path(self.temp.name)
        self.bin_dir = self.root / 'bin'
        self.bin_dir.mkdir()
        self.test_root = self.root / 'sysroot'
        self.test_root.mkdir()
        self.log_file = self.root / 'invocations.log'

        for tool in ('dnf', 'akmods', 'dracut', 'grubby', 'nvidia-smi',
                     'kill', 'renice', 'systemctl', 'reboot', 'tuned-adm'):
            self._install_fake_tool(tool)
        # What is installed: the driver package, the module built from it and
        # the kernels whose boot image holds a copy of the driver.
        for name, body in (
            ('rpm', 'case "$*" in *VERSION*) echo "${FAKE_DRIVER-620.85.02}" ;;'
                    ' *) printf "%s\\n" ${FAKE_AKMODS:-} ;; esac'),
            ('modinfo', '[ -n "${FAKE_MODULE-620.85.02}" ] || exit 1; echo "${FAKE_MODULE-620.85.02}"'),
            ('lsinitrd', 'echo usr/lib/modules/k/nvidia-wmi-ec-backlight.ko.xz\n'
                         'case " ${FAKE_STALE_IMAGES:-} " in *" $2 "*) echo usr/lib/modules/k/extra/nvidia/nvidia-drm.ko.xz ;; esac'),
        ):
            script = self.bin_dir / name
            script.write_text('#!/bin/sh\n' + body + '\n')
            script.chmod(0o755)

        real_flock = shutil.which('flock') or '/usr/bin/flock'
        if os.path.exists(real_flock):
            (self.bin_dir / 'flock').symlink_to(real_flock)

        self._write_fake_proc_stat(1234, 987654, comm='demo (worker)')
        osrelease = self.test_root / 'proc' / 'sys' / 'kernel' / 'osrelease'
        osrelease.parent.mkdir(parents=True)
        osrelease.write_text('7.3.8-200.fc44.x86_64\n')
        self._add_kernel_headers('7.3.8-200.fc44.x86_64')

        self.env = dict(
            os.environ,
            PATH=str(self.bin_dir) + ':' + os.defpath,
            LANG='tr_TR.UTF-8',
            RO_CONTROL_HELPER_TEST_MODE='1',
            RO_CONTROL_HELPER_TEST_BIN_DIR=str(self.bin_dir),
            RO_CONTROL_HELPER_TEST_ROOT=str(self.test_root),
            TEST_LOG_FILE=str(self.log_file),
        )

    def _install_fake_tool(self, name):
        script = self.bin_dir / name
        script.write_text(
            '#!/bin/sh\n'
            f'printf "tool={name}\\n" >> "$TEST_LOG_FILE"\n'
            f'printf "tool={name}\\n"\n'
            'printf "locale=%s\\n" "${LANG:-}"\n'
            'printf "lc_all=%s\\n" "${LC_ALL:-}"\n'
            'printf "path=%s\\n" "${PATH:-}"\n'
            'printf "test_mode_env=%s\\n" "${RO_CONTROL_HELPER_TEST_MODE:-}"\n'
            'printf "ld_preload=%s\\n" "${LD_PRELOAD:-}"\n'
            'for a in "$@"; do printf "arg=%s\\n" "$a"; done\n'
            'exit "${TEST_TOOL_EXIT:-0}"\n'
        )
        script.chmod(0o755)

    def _add_kernel(self, release):
        kernel = self.test_root / 'usr/lib/modules' / release
        kernel.mkdir(parents=True)
        (kernel / 'vmlinuz').write_text('')

    def _add_kernel_headers(self, release):
        headers = self.test_root / 'usr/src/kernels' / release
        headers.mkdir(parents=True)
        (headers / 'Makefile').write_text('')

    def _write_fake_proc_stat(self, pid, start_ticks, comm='proc'):
        proc_dir = self.test_root / 'proc' / str(pid)
        proc_dir.mkdir(parents=True, exist_ok=True)
        # Fields 3..21 (19 fields) followed by field 22 (starttime).
        fields = ['S'] + ['0'] * 18 + [str(start_ticks)]
        (proc_dir / 'stat').write_text(f'{pid} ({comm}) ' + ' '.join(fields) + '\n')

    def run_helper(self, *args, stdin=None, env=None):
        return subprocess.run(
            ['sh', str(HELPER), *args],
            input=stdin,
            capture_output=True,
            text=True,
            env=self.env if env is None else env,
        )

    def test_auth_check_action(self):
        res = self.run_helper('auth-check')
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIn('ro-control-helper: action: auth-check', res.stderr)
        bad = self.run_helper('auth-check', 'extra')
        self.assertEqual(bad.returncode, 64)

    def test_dnf_actions_and_exit_code_preservation(self):
        env = dict(self.env, TEST_TOOL_EXIT='42')
        res = self.run_helper('dnf-version', env=env)
        self.assertEqual(res.returncode, 42)
        self.assertIn('ro-control-helper: action-failed: dnf-version 42', res.stderr)
        self.assertIn('locale=C\n', res.stdout)
        self.assertIn('lc_all=C\n', res.stdout)
        self.assertIn('arg=--version\n', res.stdout)

        install = self.run_helper('dnf-install', 'mesa-vulkan-drivers', 'gcc-c++')
        self.assertEqual(install.returncode, 0, install.stderr)
        self.assertIn('ro-control-helper: action-done: dnf-install', install.stderr)
        self.assertIn('arg=install\narg=-y\narg=--\narg=mesa-vulkan-drivers\narg=gcc-c++\n',
                      install.stdout)

        remove = self.run_helper('dnf-remove', 'akmod-nvidia')
        self.assertEqual(remove.returncode, 0, remove.stderr)
        self.assertIn('arg=remove\narg=-y\narg=--\narg=akmod-nvidia\n', remove.stdout)

        update_all = self.run_helper('dnf-update')
        self.assertEqual(update_all.returncode, 0, update_all.stderr)
        self.assertIn('arg=update\narg=-y\n', update_all.stdout)

        clean = self.run_helper('dnf-clean-all')
        self.assertEqual(clean.returncode, 0, clean.stderr)
        self.assertIn('arg=clean\narg=all\n', clean.stdout)

    def test_nvidia_driver_batch_and_actions(self):
        batch = '\n'.join([
            'nvidia-enable-rpmfusion\t44',
            'nvidia-install-driver\tcurrent',
            'nvidia-build-akmods',
            'nvidia-rebuild-initramfs',
            'nvidia-configure-boot-args',
        ]) + '\n'
        res = self.run_helper('--batch', stdin=batch)
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIn(
            'arg=https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-44.noarch.rpm\n',
            res.stdout,
        )
        self.assertIn('arg=akmod-nvidia\n', res.stdout)
        self.assertIn('arg=nvidia-settings\n', res.stdout)
        # A fresh system has no kernel-devel; akmods needs the running kernel's.
        self.assertIn('arg=kernel-devel-7.3.8-200.fc44.x86_64\n', res.stdout)
        # Without this dnf adds the newest kernel, without its kernel-modules.
        self.assertIn('arg=kernel-devel-matched-7.3.8-200.fc44.x86_64\n', res.stdout)

        legacy = self.run_helper('nvidia-install-driver', '580xx')
        self.assertEqual(legacy.returncode, 0, legacy.stderr)
        self.assertIn('arg=akmod-nvidia-580xx\n', legacy.stdout)
        self.assertIn('arg=nvidia-settings-580xx\n', legacy.stdout)
        self.assertIn('arg=kernel-devel-7.3.8-200.fc44.x86_64\n', legacy.stdout)
        self.assertIn('tool=akmods\n', res.stdout)
        self.assertIn('tool=grubby\n', res.stdout)
        self.assertIn('arg=--args=nvidia-drm.modeset=1 nvidia-drm.fbdev=1\n', res.stdout)

        upd = self.run_helper('nvidia-update-driver', 'distro-sync', 'akmod-nvidia-580xx',
                              '3:580.196.07-1.fc44')
        self.assertEqual(upd.returncode, 0, upd.stderr)
        self.assertIn('arg=distro-sync\n', upd.stdout)
        self.assertIn('arg=akmod-nvidia-580xx-3:580.196.07-1.fc44\n', upd.stdout)
        self.assertIn('arg=nvidia-settings-580xx\n', upd.stdout)

        remove = self.run_helper('nvidia-remove-driver')
        self.assertEqual(remove.returncode, 0, remove.stderr)
        # Built modules keep the userspace driver installed if they stay.
        for spec in ('akmod-nvidia*', 'kmod-nvidia*', 'xorg-x11-drv-nvidia*',
                     'nvidia-settings*', 'nvidia-modprobe*', 'nvidia-persistenced*'):
            self.assertIn(f'arg={spec}\n', remove.stdout)
        args = self.run_helper('nvidia-configure-boot-args', '--remove')
        self.assertEqual(args.returncode, 0, args.stderr)
        self.assertIn('arg=--remove-args=nvidia-drm.modeset nvidia-drm.fbdev\n', args.stdout)

        deep = self.run_helper('nvidia-deep-clean')
        self.assertEqual(deep.returncode, 0, deep.stderr)
        self.assertIn('arg=xorg-x11-drv-nvidia*\n', deep.stdout)
        self.assertIn('arg=clean\narg=all\n', deep.stdout)

    def test_nvidia_steps_use_the_kernel_that_starts_next(self):
        for release in ('7.3.8-200.fc44.x86_64', '7.3.10-200.fc44.x86_64', '7.3.9-300.fc44.x86_64'):
            self._add_kernel(release)
        install = self.run_helper('nvidia-install-driver', 'current')
        self.assertIn('arg=kernel-devel-7.3.10-200.fc44.x86_64\n', install.stdout)
        # Its headers are missing, so the build step gets them first.
        build = self.run_helper('nvidia-build-akmods')
        self.assertEqual(build.returncode, 0, build.stderr)
        self.assertLess(build.stdout.index('arg=kernel-devel-matched-7.3.10-200.fc44.x86_64\n'),
                        build.stdout.index('tool=akmods\n'))
        self.assertIn('arg=--kernels\narg=7.3.10-200.fc44.x86_64\n', build.stdout)

    def test_nvidia_build_checks_the_module_itself(self):
        # akmods exits with 0 whether or not the build worked.
        for module in ('', '620.70.06'):
            res = self.run_helper('nvidia-build-akmods', env=dict(self.env, FAKE_MODULE=module))
            self.assertEqual(res.returncode, 1, module)
            self.assertIn('could not be built for kernel 7.3.8-200.fc44.x86_64', res.stderr)
            self.assertIn('ro-control-helper: action-failed: nvidia-build-akmods 1', res.stderr)
            self.assertNotIn('action-done', res.stderr)
        # Its log says why: the first compiler errors, not what followed.
        log = self.test_root / 'var/cache/akmods/nvidia/620.85.02-1-for-7.3.8-200.fc44.x86_64.failed.log'
        log.parent.mkdir(parents=True)
        log.write_text(
            '2026/12/22 18:11:51 akmodsbuild: nv.c:12:5: error: too few arguments\n'
            '2026/12/22 18:11:51 akmodsbuild: make: *** [Makefile:131: modules] Error 2\n'
            '2026/12/22 18:11:51 akmodsbuild: error: Bad exit status from /var/tmp/rpm-tmp.x (%build)\n')
        res = self.run_helper('nvidia-build-akmods', env=dict(self.env, FAKE_MODULE=''))
        self.assertIn('\nnv.c:12:5: error: too few arguments\nBuild log: ', res.stderr)
        self.assertNotIn('Bad exit status', res.stderr)
        # akmods --rebuild installs nothing when no module is installed yet.
        for module, rebuilds in (('620.85.02', True), ('', False)):
            res = self.run_helper('nvidia-build-akmods', '--rebuild',
                                  env=dict(self.env, FAKE_MODULE=module))
            self.assertEqual('arg=--rebuild\n' in res.stdout, rebuilds)
        self.assertNotIn('tool=dnf\n', res.stdout)

    def test_only_boot_images_with_a_driver_copy_are_written(self):
        for release in ('7.3.8-200.fc44.x86_64', '7.3.10-200.fc44.x86_64'):
            self._add_kernel(release)
        res = self.run_helper('nvidia-rebuild-initramfs')
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIn('action-done: nvidia-rebuild-initramfs', res.stderr)
        self.assertNotIn('tool=dracut', res.stdout)

        env = dict(self.env, FAKE_STALE_IMAGES='7.3.8-200.fc44.x86_64')
        res = self.run_helper('nvidia-rebuild-initramfs', env=env)
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertEqual(res.stdout.count('tool=dracut\n'), 1)
        self.assertIn('arg=--force\narg=--kver\narg=7.3.8-200.fc44.x86_64\n', res.stdout)
        self.assertNotIn('nvidia', res.stdout)

    def test_nvidia_install_replaces_another_branch_first(self):
        for installed, removes in (('akmod-nvidia', True), ('akmod-nvidia-580xx', False),
                                   ('', False)):
            res = self.run_helper('nvidia-install-driver', '580xx',
                                  env=dict(self.env, FAKE_AKMODS=installed))
            self.assertEqual(res.returncode, 0, res.stderr)
            self.assertEqual('arg=kmod-nvidia*\n' in res.stdout, removes, installed)
            self.assertIn('arg=akmod-nvidia-580xx\n', res.stdout)

    def test_video_codec_packages_per_vendor(self):
        for vendor, package in (('amd', 'mesa-va-drivers-freeworld'),
                                ('intel', 'intel-media-driver')):
            res = self.run_helper('gpu-install-video-codecs', vendor)
            self.assertEqual(res.returncode, 0, res.stderr)
            self.assertIn(f'arg={package}\n', res.stdout)
        self.assertEqual(self.run_helper('gpu-install-video-codecs', 'nvidia').returncode, 64)

    def test_nvidia_install_rejects_unreadable_or_unsafe_kernel_release(self):
        osrelease = self.test_root / 'proc' / 'sys' / 'kernel' / 'osrelease'
        for content in ('7.3.8 --nogpgcheck\n', '-7.3.8\n', '7.3.8;id\n', ''):
            osrelease.write_text(content)
            res = self.run_helper('nvidia-install-driver', 'current')
            self.assertEqual(res.returncode, 70, (content, res.stderr))
            self.assertIn('installed kernel release could not be read', res.stderr)
            self.assertNotIn('tool=dnf', res.stdout)

    def test_gpu_power_process_and_system_actions(self):
        self.assertEqual(self.run_helper('gpu-set-power-limit', '0', '250').returncode, 0)
        self.assertEqual(self.run_helper('gpu-set-persistence-mode', '0', '1').returncode, 0)
        self.assertEqual(self.run_helper('power-set-tuned-profile', 'balanced').returncode, 0)

        sig = self.run_helper('process-signal', '15', '1234', '987654')
        self.assertEqual(sig.returncode, 0, sig.stderr)
        self.assertIn('arg=-15\narg=--\narg=1234\n', sig.stdout)

        ren = self.run_helper('process-renice', '-5', '1234', '987654')
        self.assertEqual(ren.returncode, 0, ren.stderr)
        self.assertIn('arg=-n\narg=-5\narg=-p\narg=1234\n', ren.stdout)

        reb = self.run_helper('system-reboot')
        self.assertEqual(reb.returncode, 0, reb.stderr)
        self.assertIn('tool=systemctl\n', reb.stdout)
        self.assertIn('arg=reboot\n', reb.stdout)

        fw = self.run_helper('system-reboot-firmware')
        self.assertEqual(fw.returncode, 0, fw.stderr)
        self.assertIn('arg=--firmware-setup\n', fw.stdout)

        # Fallback to reboot binary when systemctl is unavailable.
        (self.bin_dir / 'systemctl').unlink()
        reb_fb = self.run_helper('system-reboot')
        self.assertEqual(reb_fb.returncode, 0, reb_fb.stderr)
        self.assertIn('tool=reboot\n', reb_fb.stdout)

    def test_enable_coolbits_writes_config_and_blocks_symlinks(self):
        res = self.run_helper('nvidia-enable-coolbits')
        self.assertEqual(res.returncode, 0, res.stderr)
        conf = self.test_root / 'etc/X11/xorg.conf.d/99-nvidia-coolbits.conf'
        self.assertTrue(conf.is_file())
        self.assertEqual(stat.S_IMODE(conf.stat().st_mode), 0o644)
        content = conf.read_text()
        self.assertIn('Option "Coolbits" "28"', content)

        # Replace config with a symlink pointing to a sentinel file and verify refusal.
        sentinel = self.root / 'sentinel.txt'
        sentinel.write_text('untouched')
        conf.unlink()
        conf.symlink_to(sentinel)
        sym_res = self.run_helper('nvidia-enable-coolbits')
        self.assertEqual(sym_res.returncode, 73)
        self.assertEqual(sentinel.read_text(), 'untouched')

    def test_legacy_raw_commands_and_invalid_arguments_are_rejected(self):
        rejected_cases = [
            ('env', 'LANG=C', 'dnf', '--version'),
            ('env', 'PATH=/tmp', 'dnf'),
            ('sh', '-c', 'true'),
            ('dnf', 'install', '-y', 'foo'),
            ('systemctl', 'start', 'sshd'),
            ('grubby', '--update-kernel=ALL', '--args=init=/bin/sh'),
            ('dnf-install',),
            ('dnf-install', '--setopt=install_weak_deps=False', 'vim'),
            ('dnf-install', '-y', 'vim'),
            ('dnf-install', '/tmp/local.rpm'),
            ('dnf-install', 'https://example.com/pkg.rpm'),
            ('dnf-install', 'xorg-*'),
            ('dnf-remove', '--allowerasing', 'bash'),
            ('nvidia-enable-rpmfusion', '1'),
            ('nvidia-enable-rpmfusion', '044'),
            ('nvidia-enable-rpmfusion', '44/../../evil'),
            ('nvidia-update-driver', 'remove', 'akmod-nvidia'),
            ('nvidia-update-driver', 'install', 'bash'),
            ('nvidia-update-driver', 'install', 'akmod-nvidia-open'),
            ('nvidia-install-driver',),
            ('nvidia-install-driver', '470xx'),
            ('nvidia-install-driver', 'current --nogpgcheck'),
            ('nvidia-update-driver', 'install', 'akmod-nvidia', '--nogpgcheck'),
            ('nvidia-build-akmods', '--kernels', 'evil'),
            ('gpu-set-power-limit', '0', '0'),
            ('gpu-set-power-limit', '0', '5000'),
            ('gpu-set-power-limit', '-1', '200'),
            ('gpu-set-persistence-mode', '0', '2'),
            ('power-set-tuned-profile', 'custom-evil'),
            ('process-signal', '9', '1', '987654'),
            ('process-signal', '9', '0', '987654'),
            ('process-signal', '9', '-1', '987654'),
            ('process-signal', '10', '1234', '987654'),
            ('process-signal', '15', '1234'),
            ('process-signal', '15', '1234', '0'),
            ('process-renice', '-21', '1234', '987654'),
            ('process-renice', '20', '1234', '987654'),
            ('process-renice', '-5', '1', '987654'),
            ('process-renice', '-5', '1234'),
            ('process-renice', '-5', '1234', '0'),
            ('system-reboot', '--force'),
            ('unknown-action', 'SECRET_TOKEN_VALUE'),
        ]
        for args in rejected_cases:
            with self.subTest(args=args):
                res = self.run_helper(*args)
                self.assertEqual(res.returncode, 64, f'Expected 64 for {args}, got {res.returncode}')
                self.assertEqual(res.stdout, '')
                self.assertNotIn('SECRET_TOKEN_VALUE', res.stderr)
        self.assertFalse(self.log_file.exists())

    def test_batch_mode_hardening_and_fail_fast(self):
        # Empty batch rejected.
        self.assertEqual(self.run_helper('--batch', stdin='\n\n').returncode, 64)
        # Extra CLI args with --batch rejected.
        self.assertEqual(self.run_helper('--batch', 'dnf-clean-all', stdin='dnf-clean-all\n').returncode, 64)
        # CRLF rejected.
        self.assertEqual(self.run_helper('--batch', stdin='dnf-clean-all\r\n').returncode, 64)
        # Malformed empty tab field rejected.
        self.assertEqual(self.run_helper('--batch', stdin='nvidia-enable-rpmfusion\t\t44\n').returncode, 64)
        # Non-batch action rejected.
        self.assertEqual(self.run_helper('--batch', stdin='system-reboot\n').returncode, 64)
        self.assertEqual(self.run_helper('--batch', stdin='process-signal\t15\t1234\n').returncode, 64)
        # Exceeding max 16 actions rejected.
        too_many = 'dnf-clean-all\n' * 17
        self.assertEqual(self.run_helper('--batch', stdin=too_many).returncode, 64)
        # Failed batch line stops following action.
        res = self.run_helper('--batch', stdin='nvidia-enable-rpmfusion\tbad\ndnf-clean-all\n')
        self.assertEqual(res.returncode, 64)
        self.assertEqual(res.stdout, '')

    def test_environment_sanitization_and_production_isolation(self):
        env = dict(self.env, LD_PRELOAD='/tmp/fake.so')
        res = self.run_helper('dnf-clean-all', env=env)
        self.assertEqual(res.returncode, 0, res.stderr)
        self.assertIn('path=/usr/sbin:/usr/bin:/sbin:/bin\n', res.stdout)
        self.assertIn('test_mode_env=\n', res.stdout)
        self.assertIn('ld_preload=\n', res.stdout)
        self.log_file.unlink()

        # Without RO_CONTROL_HELPER_TEST_MODE=1, fake tools in PATH and TEST_BIN_DIR are ignored.
        prod_env = dict(
            os.environ,
            PATH=str(self.bin_dir) + ':' + os.defpath,
            RO_CONTROL_HELPER_TEST_BIN_DIR=str(self.bin_dir),
            TEST_LOG_FILE=str(self.log_file),
        )
        prod_env.pop('RO_CONTROL_HELPER_TEST_MODE', None)
        res_prod = self.run_helper('dnf-version', env=prod_env)
        self.assertFalse(self.log_file.exists(), 'Production mode must not invoke fake test binary')
        self.assertNotIn('tool=dnf', res_prod.stdout)
        self.assertNotEqual(res_prod.returncode, 64)

    def test_missing_tool_returns_127(self):
        (self.bin_dir / 'grubby').unlink()
        res = self.run_helper('nvidia-configure-boot-args')
        self.assertEqual(res.returncode, 127)
        self.assertIn('required tool not found: grubby', res.stderr)

    def test_process_identity_verification_blocks_pid_reuse_and_exited(self):
        # Mismatched start time (simulated PID reuse) must abort without invoking kill/renice.
        sig_mismatch = self.run_helper('process-signal', '15', '1234', '111111')
        self.assertEqual(sig_mismatch.returncode, 75)
        self.assertIn('process identity mismatch', sig_mismatch.stderr)

        ren_mismatch = self.run_helper('process-renice', '-5', '1234', '111111')
        self.assertEqual(ren_mismatch.returncode, 75)
        self.assertIn('process identity mismatch', ren_mismatch.stderr)

        # Missing /proc/<pid>/stat (exited process) must abort cleanly.
        sig_exited = self.run_helper('process-signal', '15', '9999', '987654')
        self.assertEqual(sig_exited.returncode, 66)
        self.assertIn('exited', sig_exited.stderr)

        self.assertFalse(self.log_file.exists())

    def test_category_polkit_enforcement_isolates_privileged_actions(self):
        pkcheck_log = self.root / 'pkcheck.log'
        pkcheck_script = self.bin_dir / 'pkcheck'
        pkcheck_script.write_text(
            '#!/bin/sh\n'
            f'printf "%s\\n" "$*" >> "{pkcheck_log}"\n'
            'exit "${TEST_PKCHECK_EXIT:-0}"\n'
        )
        pkcheck_script.chmod(0o755)

        allow_env = dict(self.env, RO_CONTROL_HELPER_TEST_PKEXEC_UID='1000', TEST_PKCHECK_EXIT='0')
        missing_caller = self.run_helper('system-reboot', env=allow_env)
        self.assertEqual(missing_caller.returncode, 126)
        self.assertIn('cannot verify caller identity', missing_caller.stderr)
        self.assertFalse(pkcheck_log.exists())
        self.assertFalse(self.log_file.exists())

        self._write_fake_proc_stat(os.getpid(), 554433, comm='ro-control')

        # Denied by category policy -> exit 126 and never run target tool.
        deny_env = dict(self.env, RO_CONTROL_HELPER_TEST_PKEXEC_UID='1000', TEST_PKCHECK_EXIT='1')
        for args, expected_policy in [
            (('system-reboot',), 'io.github.ProjectRoASD.rocontrol.system-reboot'),
            (('process-signal', '15', '1234', '987654'), 'io.github.ProjectRoASD.rocontrol.manage-processes'),
            (('gpu-set-power-limit', '0', '250'), 'io.github.ProjectRoASD.rocontrol.manage-power'),
            (('nvidia-enable-coolbits',), 'io.github.ProjectRoASD.rocontrol.manage-fan'),
        ]:
            with self.subTest(args=args):
                res = self.run_helper(*args, env=deny_env)
                self.assertEqual(res.returncode, 126)
                self.assertIn(expected_policy, res.stderr)
        self.assertFalse(self.log_file.exists())

        # Allowed by category policy -> succeeds, logs exact action-id, and
        # passes 3-tuple PID,START_TIME,UID to pkcheck.
        pkcheck_log.unlink(missing_ok=True)
        res = self.run_helper('system-reboot', env=allow_env)
        self.assertEqual(res.returncode, 0, res.stderr)
        logged_pkcheck = pkcheck_log.read_text()
        self.assertIn('--action-id io.github.ProjectRoASD.rocontrol.system-reboot', logged_pkcheck)
        self.assertIn(f'--process {os.getpid()},554433,1000', logged_pkcheck)

        # Driver actions do not redundantly invoke pkcheck (already authorized by pkexec).
        pkcheck_log.unlink()
        drv = self.run_helper('dnf-clean-all', env=allow_env)
        self.assertEqual(drv.returncode, 0, drv.stderr)
        self.assertFalse(pkcheck_log.exists())

    def test_machine_wide_driver_lock_blocks_concurrent_transactions(self):
        lock_dir = self.test_root / 'run/lock/ro-control'
        lock_dir.mkdir(parents=True, exist_ok=True)
        lock_file = lock_dir / 'driver-transaction.lock'
        with lock_file.open('a+') as fh:
            fcntl.flock(fh.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
            try:
                blocked = self.run_helper('dnf-clean-all')
                self.assertEqual(blocked.returncode, 75)
                self.assertIn('another driver transaction is already in progress', blocked.stderr)
                self.assertFalse(self.log_file.exists())
            finally:
                fcntl.flock(fh.fileno(), fcntl.LOCK_UN)

        # After lock release, driver transaction proceeds normally.
        ok = self.run_helper('dnf-clean-all')
        self.assertEqual(ok.returncode, 0, ok.stderr)

        # Symlink at lock file path must be rejected.
        sentinel = self.root / 'lock-sentinel'
        sentinel.write_text('safe')
        lock_file.unlink()
        lock_file.symlink_to(sentinel)
        sym = self.run_helper('dnf-clean-all')
        self.assertEqual(sym.returncode, 73)
        self.assertEqual(sentinel.read_text(), 'safe')

        # Symlink at lock directory path must also be rejected.
        lock_file.unlink()
        lock_dir.rmdir()
        dir_target = self.root / 'dir-target'
        dir_target.mkdir()
        lock_dir.symlink_to(dir_target)
        sym_dir = self.run_helper('dnf-clean-all')
        self.assertEqual(sym_dir.returncode, 73)
        self.assertFalse((dir_target / 'driver-transaction.lock').exists())


if __name__ == '__main__':
    unittest.main()
