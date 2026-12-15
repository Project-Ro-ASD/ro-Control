# Build & Development Guide

This document details the build prerequisites, compilation steps, test execution, and packaging procedures for developers and OS maintainers. ro-Control targets **Fedora-based Ro-ASD** only.

---

## 1. Build Prerequisites

### Fedora / Ro-ASD
```bash
sudo dnf install -y \
  cmake extra-cmake-modules gcc-c++ ninja-build \
  qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qttools-devel qt6-qtwayland-devel \
  kf6-qqc2-desktop-style kf6-knotifications-devel polkit-devel dbus-daemon \
  python3 /usr/bin/flock systemd-devel systemd-rpm-macros desktop-file-utils appstream \
  pciutils mokutil kmod lm_sensors rpm-build
```

---

## 2. Compiling from Source

```bash
# 1. Clone the repository
git clone https://github.com/Project-Ro-ASD/ro-Control.git
cd ro-Control

# 2. Configure build tree with CMake and Ninja
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTS=ON

# 3. Compile all targets
cmake --build build --parallel $(nproc)
```

---

## 3. Running Tests

The test suite uses **QtTest** and **CTest**. The D-Bus tests start private buses with `dbus-daemon` and use temporary policy files, fake hardware providers, and a test Polkit authority.

```bash
ctest --test-dir build --output-on-failure --verbose
```

---

## 4. Building RPM Packages Locally

Build RPMs from the current commit using the same source layout as the
[release workflow](../.github/workflows/release.yml):

```bash
mkdir -p ~/rpmbuild/SOURCES ~/rpmbuild/SPECS
VERSION=$(git show HEAD:CMakeLists.txt | awk '/^project\(ro-control/{getline; print $2}')
ARCHIVE_ROOT="ro-control-${VERSION}"
git archive --format=tar.gz --prefix="${ARCHIVE_ROOT}/" \
  --output="${HOME}/rpmbuild/SOURCES/${ARCHIVE_ROOT}.tar.gz" HEAD
git show HEAD:packaging/rpm/ro-control.spec > "${HOME}/rpmbuild/SPECS/ro-control.spec"

rpmbuild -ba "${HOME}/rpmbuild/SPECS/ro-control.spec" \
  --define "_topdir ${HOME}/rpmbuild" \
  --define "upstream_version ${VERSION}"
```

Binary RPMs go to `~/rpmbuild/RPMS/<arch>/` and source RPMs go to
`~/rpmbuild/SRPMS/`. The spec supplies the package release and Fedora supplies
the distribution suffix. For example, RC1 on Fedora 44 x86_64 produces
`ro-control-1.4.0-0.1.rc1.fc44.x86_64.rpm` and
`ro-control-1.4.0-0.1.rc1.fc44.src.rpm`.

## 5. Local validation

Run the build and CTest commands above before opening a PR. For packaging
changes, also validate the desktop and AppStream metadata:

```bash
desktop-file-validate data/icons/io.github.projectroasd.rocontrol.desktop
appstreamcli validate --no-net data/icons/io.github.projectroasd.rocontrol.metainfo.xml
```

See the [contributor guide](../CONTRIBUTING.md) and the
[Fedora 44 Ro-Repo V2 publishing procedure](RELEASE-V2.md).
