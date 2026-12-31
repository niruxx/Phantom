# Create the source archive from a checkout:
# git archive --prefix=phantom-displays-2026.12/ -o phantom-displays-2026.12.tar.gz HEAD
Name:           phantom-displays
Version:        2026.12
Release:        1%{?dist}
Summary:        Native virtual display manager for Plasma Wayland
# The project itself declares no license; the bundled protocol XML files are LGPL/MIT.
License:        LicenseRef-Unknown AND LGPL-2.1-or-later AND MIT
URL:            https://github.com/niruxx/Phantom
Source0:        %{name}-%{version}.tar.gz
ExclusiveArch:  x86_64

BuildRequires:  cmake
BuildRequires:  ninja-build
BuildRequires:  gcc-c++
BuildRequires:  pkgconf-pkg-config
BuildRequires:  qt6-qtbase-devel
BuildRequires:  wayland-devel
BuildRequires:  desktop-file-utils

Requires:       hicolor-icon-theme
Requires:       qt6-qtsvg%{?_isa}
Requires:       /usr/bin/kscreen-doctor
Requires:       /usr/bin/kwin_wayland
Requires:       pipewire

%description
Phantom manages virtual displays in an existing KDE Plasma Wayland session,
with a Qt 6 desktop window, an optional tray menu and a local command line.

%prep
%autosetup

%build
%cmake -G Ninja
%cmake_build

%install
%cmake_install

%check
%ctest
desktop-file-validate %{buildroot}%{_datadir}/applications/org.phantom.Displays.desktop

%files
%license screencast.xml presentation-time.xml xdg-shell.xml
%doc README.md DESIGN.md
%{_bindir}/phantom
%{_datadir}/applications/org.phantom.Displays.desktop
%{_datadir}/icons/hicolor/scalable/apps/phantom.svg

%changelog
* Thu Dec 31 2026 niruxxdaboi - 2026.12-1
- Switch to calendar versioning

* Tue Dec 29 2026 niruxxdaboi - 0.2.0-1
- Initial Fedora package
