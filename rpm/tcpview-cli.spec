Name:           tcpview-cli
Version:        1.0.0
Release:        1%{?dist}
Summary:        Console viewer of network connections, processes and open files

License:        GPL-3.0-or-later
URL:            https://github.com/chipmunk-sm/tcpview-cli
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.12
BuildRequires:  gcc-c++
BuildRequires:  ncurses-devel
Recommends:     sudo
Recommends:     whois

%description
tcpview-cli is an interactive terminal application, similar to top and
htop, that shows TCP, UDP and RAW sockets with their state, remote host
and owning process, a tree of all processes and their open files.
It works over SSH and has no GUI dependencies.

%prep
%autosetup

%build
%cmake -DCMAKE_BUILD_TYPE=Release -DTCPVIEW_TESTS=ON %{?tcpview_werror:-DTCPVIEW_WERROR=ON}
%cmake_build

%install
%cmake_install

%check
%ctest

%files
%license LICENSE
%doc README.md
%{_bindir}/tcpview-cli

%changelog
* Fri Dec 04 2026 chipmunk.sm <dannico@linuxmail.org> - 1.0.0-1
- Console rewrite: connections, process tree and open files views
