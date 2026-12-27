# The SDK ships static libraries, so they must not contain LTO bytecode.
%global _lto_cflags %{nil}

Name:           mofai
Version:        %{mofai_version}
Release:        %{?mofai_release}%{!?mofai_release:1}%{?dist}
Summary:        Modular C++20 game engine
# Mofai is Apache-2.0; the rest covers the bundled, statically linked libraries.
License:        Apache-2.0 AND LGPL-2.0-or-later AND BSD-3-Clause AND MIT AND Zlib
URL:            https://github.com/forbiddentypev/Mofai
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake ninja-build gcc gcc-c++ python3 python3-jinja2 desktop-file-utils
BuildRequires:  zlib-devel mesa-libGL-devel mesa-libEGL-devel
BuildRequires:  libX11-devel libXext-devel libXrandr-devel libXcursor-devel libXi-devel libXfixes-devel
BuildRequires:  wayland-devel wayland-protocols-devel libxkbcommon-devel libdecor-devel
BuildRequires:  pipewire-devel pulseaudio-libs-devel alsa-lib-devel systemd-devel dbus-devel

%description
Mofai is a modular game engine foundation written in C++20.

%package editor
Summary:        Mofai game engine editor
# SDL loads these at run time, so RPM cannot detect them.
Requires:       libX11 libXext libXrandr libXcursor libXi libXfixes
Requires:       libwayland-client libwayland-cursor libwayland-egl libxkbcommon
Requires:       libglvnd-glx libglvnd-egl mesa-dri-drivers
Recommends:     libdecor pipewire-libs pulseaudio-libs
Recommends:     %{name}-devel%{?_isa} = %{version}-%{release}

%description editor
The Mofai Editor, for creating scenes, materials and game projects.

%package devel
Summary:        Mofai Runtime SDK
Requires:       cmake gcc-c++ zlib-devel

%description devel
Headers, static libraries, CMake package files and MofaiHeaderTool for
building games with Mofai.

%prep
%autosetup

%build
%cmake -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_SHARED_LIBS=OFF \
    -DBUILD_TESTING=OFF \
    -DMOFAI_INSTALL_EDITOR=ON \
    -DSDL_INSTALL=OFF \
    -DSDL_UNINSTALL=OFF \
    -DSPDLOG_INSTALL=OFF
%cmake_build

%install
%cmake_install
mkdir -p third-party-licenses
for f in Engine/External/{Assimp/LICENSE,Bullet/LICENSE.txt,ImGui/LICENSE.txt,OpenALSoft/COPYING,OpenALSoft/LICENSE-pffft,OpenALSoft/LICENSE.BSD-3-Clause.txt,SDL3/LICENSE.txt,glad/LICENSE,spdlog/LICENSE,stb/LICENSE}; do
    cp "$f" "third-party-licenses/$(basename "$(dirname "$f")")-$(basename "$f")"
done

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/mofai-editor.desktop

%files editor
%license LICENSE third-party-licenses
%doc README.md
%{_bindir}/mofai-editor
%{_datadir}/applications/mofai-editor.desktop

%files devel
%license LICENSE third-party-licenses
%{_bindir}/MofaiHeaderTool
%{_includedir}/mofai/
%{_libdir}/mofai/
%{_libdir}/cmake/Mofai/

%changelog
* Sun Dec 27 2026 Mofai maintainers <noreply@github.com> - 0.1.3-1
- Initial Fedora packaging
