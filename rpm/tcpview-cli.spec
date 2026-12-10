Name:           tcpview-cli
Version:        1.1.0
Release:        1%{?dist}
Summary:        Console viewer of network connections, processes and open files

License:        GPL-3.0-or-later
URL:            https://github.com/chipmunk-sm/TcpViewCli
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.12
BuildRequires:  gcc-c++
BuildRequires:  ncurses-devel
BuildRequires:  desktop-file-utils
Requires:       hicolor-icon-theme
Recommends:     sudo
Recommends:     whois

%description
tcpview-cli is an interactive terminal application, similar to top and
htop, that shows TCP, UDP and RAW sockets with their state, remote host
and owning process, a tree of all processes and their open files.
It works over SSH and has no GUI toolkit dependencies.

%prep
%autosetup

%build
%cmake -DCMAKE_BUILD_TYPE=Release -DTCPVIEW_TESTS=ON %{?tcpview_werror:-DTCPVIEW_WERROR=ON}
%cmake_build

%install
%cmake_install

%check
%ctest
desktop-file-validate %{buildroot}%{_datadir}/applications/%{name}.desktop

%files
%license LICENSE
%doc README.md
%{_bindir}/tcpview-cli
%{_datadir}/applications/%{name}.desktop
%{_datadir}/icons/hicolor/scalable/apps/%{name}.svg

%changelog
* Thu Dec 10 2026 chipmunk.sm <dannico@linuxmail.org> - 1.1.0-1
- Record: inet sockets are listed through netlink sock_diag, /proc/net stays as fallback
- Record: kernel socket destroy events log connections shorter than the sample period as short
- Packaging: Copr and Launchpad builds, fixed homepage URL
- Desktop menu entry and icon

* Fri Dec 04 2026 chipmunk.sm <dannico@linuxmail.org> - 1.0.0-1
- Console rewrite: connections, process tree and open files views
