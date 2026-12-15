%global upstream_version %{!?upstream_version:1.4.0}%{?upstream_version}
%global upstream_suffix -rc.1
%global package_release 0.1.rc1
%global debug_package %{nil}

Name:           ro-control-preview
Version:        %{upstream_version}
Release:        %{package_release}%{?dist}
Summary:        Read-only ro-Control inventory and telemetry preview
License:        GPL-3.0-or-later
URL:            https://github.com/Project-Ro-ASD/ro-Control
Source0:        https://github.com/Project-Ro-ASD/ro-Control/archive/refs/tags/v%{version}%{?upstream_suffix}.tar.gz#/%{name}-%{version}.tar.gz
ExclusiveArch:  x86_64 aarch64

BuildRequires:  cmake
BuildRequires:  gcc-c++
BuildRequires:  ninja-build
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel
BuildRequires:  desktop-file-utils
BuildRequires:  python3
Requires:       qt6-qtdeclarative
Requires:       qt6-qtwayland
Conflicts:      ro-control

%description
Read-only access to basic hardware inventory and local telemetry.
The preview uses a dedicated executable and desktop entry.

%prep
%autosetup -c -T -n %{name}-%{version}
tar -xzf %{SOURCE0} --strip-components=1

%build
%cmake -DBUILD_READ_ONLY_PREVIEW=ON -DCMAKE_SKIP_INSTALL_RPATH=ON
%cmake_build

%install
%cmake_install

%check
python3 packaging/scripts/check-preview.py %{buildroot}%{_bindir}/ro-control-preview
desktop-file-validate %{buildroot}%{_datadir}/applications/io.github.projectroasd.rocontrol.preview.desktop

%files
%license LICENSE
%doc THIRD_PARTY_NOTICES.md
%{_bindir}/ro-control-preview
%{_datadir}/applications/io.github.projectroasd.rocontrol.preview.desktop
