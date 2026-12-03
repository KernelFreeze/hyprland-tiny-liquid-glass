# rpkg template: Copr renders the {{{ }}} macros from the git checkout before
# building the source RPM. To build locally, run `rpkg local` or `rpkg srpm`.

# Plugins are loaded with dlopen; nothing should depend on their sonames.
%global __provides_exclude_from ^%{_libdir}/hyprland/.*\\.so$

Name:           hyprland-tiny-liquid-glass
Version:        0.1.0
# The release counts commits, so every commit is an upgrade. It can't carry
# the Hyprland version: that is only known once hyprland-devel is installed,
# and mock rejects a source RPM whose name changes when it is rebuilt in the
# buildroot. A rebuild for a new Hyprland therefore needs a new commit.
Release:        {{{ git rev-list --count HEAD }}}%{?dist}
Summary:        Liquid glass behind Hyprland windows

License:        MIT OR Apache-2.0
URL:            https://github.com/KernelFreeze/hyprland-tiny-liquid-glass
VCS:            {{{ git_dir_vcs }}}
Source:         {{{ git_dir_pack }}}

BuildRequires:  cmake >= 3.27
BuildRequires:  gcc-c++
BuildRequires:  hyprland-devel
BuildRequires:  pkgconfig(hyprwayland-scanner)
BuildRequires:  pkgconfig(hyprland)
BuildRequires:  pkgconfig(libdrm)
BuildRequires:  pkgconfig(libinput)
BuildRequires:  pkgconfig(libudev)
BuildRequires:  pkgconfig(pangocairo)
BuildRequires:  pkgconfig(pixman-1)
BuildRequires:  pkgconfig(wayland-server)
BuildRequires:  pkgconfig(xkbcommon)

# Hyprland refuses to load a plugin built against another Hyprland. The
# version is defined by hyprland-devel, so it is only known in the buildroot.
%{?_hyprland_version:Requires: hyprland = %{_hyprland_version}}

%description
A Hyprland plugin that draws liquid glass behind windows chosen by class: the
backdrop is blurred, refracted through a curved rim and lit along the edge.
Applications need no changes; the glass shows through wherever a window is
translucent. Applications can also ask for glass beneath parts of their
surfaces through the tiny-liquid-glass-v1 Wayland protocol.

%prep
{{{ git_dir_setup_macro }}}

%build
# Without the exact Hyprland version, the package would install next to a
# Hyprland that refuses to load it.
test -n "%{?_hyprland_version}" || { echo "hyprland-devel does not define %%_hyprland_version" >&2; exit 1; }
%cmake
%cmake_build

%install
%cmake_install

%files
%license LICENSE-MIT LICENSE-APACHE
%doc README.md
%dir %{_libdir}/hyprland
%{_libdir}/hyprland/liquid-glass.so

%changelog
* Wed Dec 02 2026 Celeste Peláez <celeste@etheryal.net> - 0.1.0-1
- First release
