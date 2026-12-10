# tcpview-cli (Experimental / not manually tested)

[![build](https://github.com/chipmunk-sm/TcpViewCli/actions/workflows/build.yml/badge.svg)](https://github.com/chipmunk-sm/TcpViewCli/actions/workflows/build.yml)
[![Dependabot Updates](https://github.com/chipmunk-sm/TcpViewCli/actions/workflows/dependabot/dependabot-updates/badge.svg)](https://github.com/chipmunk-sm/TcpViewCli/actions/workflows/dependabot/dependabot-updates)
[![Copr build status](https://copr.fedorainfracloud.org/coprs/chipmunk-sm/TcpViewCli/package/tcpview-cli/status_image/last_build.png)](https://copr.fedorainfracloud.org/coprs/chipmunk-sm/TcpViewCli/package/tcpview-cli/)

Console viewer of network connections, processes and open files for Linux.

`tcpview-cli` is the terminal version of [TcpView For Linux](https://github.com/chipmunk-sm/tcpview).
It is an interactive full-screen tool in the spirit of `top` and `htop`: no GUI toolkit dependencies,
works over SSH and inside `tmux` / `screen`, and can print a snapshot for scripts.

```
 tcpview-cli  host  up 3d 04:05  load 0.10 0.08 0.05  mem 1.2G/7.8G [sudo]                12:00:01
 1 Connections   2 Processes   3 Files   42 sockets (tcp:20 udp:12 tcp6:10), listen 8, established 9
Protocol Local Address Local Port State       Remote Host Remote Address Remote Port User Time              PID Process
tcp      XXX.XXX.XXX.XXX  22 (ssh)   listen      *           YYY.YYY.YYY.YYY   0           root 26-12-01 10:00:01 812 sshd: /usr/sbin/sshd -D
tcp      XXX.XXX.XXX.XXX  22 (ssh)   established laptop.lan  YYY.YYY.YYY.YYY   53412       root 26-12-01 10:02:11 9120 sshd: user [priv]
F1Help F2Sudo F3Filter F4Whois F5Pause F6Record F7Kill F8Save F9Sort F10Quit
```

## Install

Ubuntu (22.04 Jammy and newer), packages built by
[Launchpad](https://launchpad.net/~chipmunk.sm/+archive/ubuntu/ppa) from `main`:

```bash
sudo add-apt-repository ppa:chipmunk.sm/ppa
sudo apt-get update
sudo apt-get install tcpview-cli
```

The `.deb` files can also be downloaded from the
[package list](https://launchpad.net/~chipmunk.sm/+archive/ubuntu/ppa/+packages).

Fedora (45, x86_64 and aarch64), packages built by
[Copr](https://copr.fedorainfracloud.org/coprs/chipmunk-sm/TcpViewCli/) from `main`:

```bash
sudo dnf copr enable chipmunk-sm/TcpViewCli
sudo dnf install tcpview-cli
```

If `dnf copr` is unknown, install the plugin first: `sudo dnf install dnf5-plugins`.

The packages add a menu entry, "TcpView CLI", that opens the program in a terminal.
Updates arrive with the usual `apt-get upgrade` / `dnf upgrade`. Other systems: see [Build](#build).

## Views

| Key | View        | Content                                                                                   |
|-----|-------------|-------------------------------------------------------------------------------------------|
| `1` | Connections | TCP, UDP and RAW sockets (IPv4 and IPv6) with state, hosts, owner process                 |
| `2` | Processes   | Every process as a tree (or flat list): CPU, memory, threads, network sockets, open fds   |
| `3` | Files       | Open file descriptors of all processes or of one process, sockets and pipes are described |

`Tab` / `Shift-Tab` cycle the views. `l` on a connection or a process opens its files,
`F4` in the Files view jumps back to the process in the tree.

## Features

- Rows colored by connection state, process state or file type
- Closed connections stay visible as `removed` for a while, Record mode keeps them
  and writes every opened, changed and closed connection to a CSV log
- Host names resolved in the background, port service names from `/etc/services`
- Process tree with collapse / expand, kernel threads and "network only" switches
- Open files with socket endpoints, unix socket paths and pipe peers
- Processes and files of all users as root or through a `sudo` helper (F2)
- Live filter with case-insensitive regular expressions (tree keeps the ancestors of matches)
- Sorting by any column, show / hide columns, settings saved per view
- Kill a process: choose a signal, then confirm
- Whois lookup for the remote address
- Copy a row to the local clipboard over SSH (OSC 52)
- Export the current view to CSV, JSON or text, also non-interactively
- Mouse support: tabs, column titles, rows and the bottom bar are clickable

## Keys

| Key            | Alias       | Action                                                          |
|----------------|-------------|-----------------------------------------------------------------|
| F1             | `h` `?`     | Help                                                            |
| F2             | `P`         | Read processes of all users (runs a helper with `sudo`)         |
| F3             | `/` `f`     | Filter                                                          |
| F4             | `w`         | Connections: whois, Processes: open files, Files: show process  |
| F5             | `p` `Space` | Pause / resume                                                  |
| F6             |             | Main switch of the view: Record, Tree, All processes            |
| F7             | `k`         | Kill the process of the selected row (signal choice, confirm)   |
| F8             | `s`         | Save the rows of the view to a CSV, JSON or text file           |
| F9             | `o`         | Choose sort column                                              |
| F10            | `q`         | Quit                                                            |
| `1` `2` `3`    | `Tab`       | Switch view                                                     |
| `l`            |             | Open files of the process of the selected row                   |
| `y`            |             | Copy the selected row to the clipboard                          |
| `+` `-`        |             | Expand / collapse a tree branch                                 |
| `<` `>` `i`    |             | Sort by previous / next column, invert order                    |
| `c`            |             | Show / hide columns                                             |
| Enter          |             | Details of the selected row                                     |
| Esc            |             | Clear filter                                                    |
| `Ctrl-L`       |             | Redraw and read data now                                        |

View switches: `r` Record (Connections), `t` Tree, `K` kernel threads, `n` network only (Processes),
`a` all processes (Files).

Letter aliases exist because function keys are not always delivered by every terminal and multiplexer.

## Command line

```
tcpview-cli [options]

  -v, --view <name>       Start view: connections, processes, files
  -p, --pid <pid>         Show open files of one process (files view)
  -n, --no-dns            Do not resolve host names
  -i, --interval <ms>     Refresh interval in milliseconds (default 1000)
  -t, --timeout <sec>     Keep removed connections for <sec> seconds (default 10)
  -f, --filter <regex>    Initial filter
  -s, --sort <column>     Sort column key of the view (see --columns)
  -r, --reverse           Reverse sort order
      --once              Print the view as a text table and exit
      --json              Print the view as JSON and exit
      --csv               Print the view as CSV and exit
      --columns           List column keys of every view and exit
      --no-mouse          Disable mouse support
  -c, --config <path>     Configuration file
  -h, --help              Show help
  -V, --version           Show version
```

Examples:

```bash
tcpview-cli -n -f established
tcpview-cli -v processes -f nginx
sudo tcpview-cli --json -s remote_address > connections.json
sudo tcpview-cli --once -v files -p 1234
tcpview-cli --csv -v processes -s memory -r
```

## Record log

F6 (or `r`) in the Connections view turns on Record mode: closed connections stay in the table
and, at the same time, are written to a log file

```
~/Downloads/TcpView/connections-YYYYMMDD-HHMMSS.csv
```

The download directory is taken from `XDG_DOWNLOAD_DIR` (`~/.config/user-dirs.dirs`), then
`~/Downloads` or `~/Download`. Without one the log goes to `~/TcpView`. The `TcpView` folder
is created when missing. Every Record session starts a new file.

The file is CSV with the columns of the view after `Event Time` and `Event`:

| Event     | Meaning                                                       |
|-----------|---------------------------------------------------------------|
| `present` | Connection already existed when recording started             |
| `open`    | New connection                                                |
| `state`   | TCP state changed                                             |
| `close`   | Connection disappeared, the row shows its last state          |
| `owner`   | The owning process became known after `open` or `present`     |
| `short`   | Connection opened and closed between two samples (kernel event), no user and no PID |
| `lost`    | Kernel socket events were dropped (very large burst)          |
| `pause`   | Pause (F5) started, nothing is recorded until `resume`        |
| `resume`  | Pause ended                                                   |
| `gap`     | Samples were dropped because the screen was not updated in time |

A listener that is closed and opened again on the same port between two samples is logged as
`close` and `open` (the socket inode changed).

When the folder or the file cannot be written, a warning is shown, the title shows
`[record: memory]` and the connections are kept in memory only. The title shows `[record: file]`
while the log is written. The path is printed when `tcpview-cli` exits.

While Record is on, the TCP and UDP socket list is sampled every
`record_interval_ms` (default 100 ms, randomized by +-25% so periodic sockets are not missed
systematically) in a separate thread, independent of the full refresh. The sampler asks the kernel
through netlink `sock_diag` (no root needed, several times faster than parsing `/proc/net` on hosts
with many sockets) and falls back to `/proc/net` per protocol when netlink is unavailable. The full
refresh only adds process owners. The sample period grows to 5x the time one sample takes on hosts
with many sockets. `record_interval_ms: 0` turns sampling off and Record uses the normal refresh only.

TCP and UDP sockets that live shorter than one sample are reported by the kernel when they close
(netlink socket destroy events, no root needed) and logged as `short`. The kernel does not tell
the user or the process of such a socket, and sockets that were never bound to a port are not
reported. `short` rows stay in the table only `remove_timeout_sec` (at most the last 1000); the log
keeps all of them. The title shows `+ev` while kernel events are received. When they are not
available (old kernel, container seccomp profile) a warning is shown and recording continues with
sampling only. Without root a burst of many thousands of sockets in a moment can overflow the
event buffer; this is logged as `lost`.

## Processes of other users

Without root access only your own processes show their open files and sockets.
Press F2 to start a helper with `sudo`: the screen is suspended, `sudo` asks for the password
in the terminal, then the helper runs in the background and sends complete snapshots
to `tcpview-cli` through a FIFO in a private directory (`$XDG_RUNTIME_DIR` or `/tmp`, mode `0700`).
Press F2 again to stop it. When `tcpview-cli` itself runs as root no helper is needed.

## Clipboard over SSH

`y` uses the OSC 52 escape sequence, so the row lands in the clipboard of the machine
where the terminal emulator runs (xterm, kitty, Alacritty, WezTerm, foot, Windows Terminal, iTerm2).
In `tmux` enable `set -g set-clipboard on` (or `allow-passthrough on`).

## Configuration

Settings are stored in `~/.config/tcpview-cli/config.json` (or `$XDG_CONFIG_HOME/tcpview-cli/config.json`).
Visible columns, sorting, switches of every view and the last view are saved on exit,
everything else can be edited by hand:

```json
{
  "interval_ms": 1000,
  "remove_timeout_sec": 10,
  "record_interval_ms": 100,
  "resolve_dns": true,
  "mouse": true,
  "export_directory": "~",
  "start_view": "connections",
  "views": {
    "processes": {
      "sort": { "column": "cpu", "descending": true },
      "columns": ["pid", "user", "state", "cpu", "memory", "command"],
      "toggles": { "tree": true, "kernel": false, "network": false }
    }
  },
  "colors": {
    "established": { "fg": "green", "bg": "default" },
    "proc_running": { "fg": "green", "bg": "default", "bold": true },
    "file_socket": { "fg": "cyan", "bg": "default" }
  }
}
```

Color names: `default`, `black`, `red`, `green`, `yellow`, `blue`, `magenta`, `cyan`, `white`
and `bright_*` variants. Style keys:

- connection states: `empty`, `established`, `syn_sent`, `syn_recv`, `fin_wait1`, `fin_wait2`, `time_wait`,
  `unconnected`, `close_wait`, `last_ack`, `listen`, `closing`, `closed`, `removed`
- processes: `proc_running`, `proc_zombie`, `proc_disk`, `proc_stopped`, `proc_kernel`, `context`
- files: `file_socket`, `file_pipe`, `file_device`, `file_anon`, `file_memfd`, `file_deleted`
- interface: `header`, `header_sort`, `selected`, `title`, `tab`, `tab_active`, `footer_key`, `footer_label`,
  `footer_active`, `status`, `error`, `popup`, `popup_title`

## Export format

CSV has a header row with column titles and one row per line with all columns.
JSON contains every column by its key. Numeric columns are numbers; when the displayed text
differs from the value a `<key>_text` field is added. Tree views add `depth` and `parent`.

```json
{
  "generated": "2026-12-01T10:00:00+0000",
  "view": "connections",
  "count": 1,
  "rows": [
    {
      "protocol": "tcp",
      "local_host": null,
      "local_address": "0.0.0.0",
      "local_port": 22,
      "local_port_text": "22 (ssh)",
      "state": "listen",
      "remote_host": "*",
      "remote_address": "0.0.0.0",
      "remote_port": 0,
      "user": "root",
      "inode": 16461,
      "rx_queue": 0,
      "tx_queue": 0,
      "time": 1796112001,
      "time_text": "26-12-01 10:00:01",
      "pid": 812,
      "process": "sshd: /usr/sbin/sshd -D"
    }
  ]
}
```

## How does it work?

Every refresh is one snapshot built in stages:

1. `/proc/loadavg`, `/proc/uptime`, `/proc/meminfo` - system summary
2. `/proc/net/{tcp,udp,raw}{,6}` - internet sockets
3. `/proc/net/unix` - unix socket paths
4. `/proc/<pid>/stat`, `/proc/<pid>/cmdline` - processes
5. `/proc/<pid>/fd/*` - open files, `socket:[inode]` links connect sockets to processes

The snapshot is read in a background thread (or by the root helper) and handed to the views.

## Build

Dependencies: a C++17 compiler, CMake 3.12+ and ncurses with wide character support.

```bash
sudo apt-get install build-essential cmake libncurses-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
sudo cmake --install build
```

Build and try in Docker:

```bash
docker build -t tcpview-cli .
docker run --rm -it --net=host --pid=host --cap-add SYS_PTRACE tcpview-cli
```

Debian package:

```bash
sudo apt-get install devscripts debhelper
dpkg-buildpackage -us -uc -b
```

Fedora (45 and newer) RPM, built in Docker; the packages land in `dist/`:

```bash
docker build -f Dockerfile.fedora --target rpm -o dist .
docker build -f Dockerfile.fedora -t tcpview-cli:fedora .
docker run --rm -it --net=host --pid=host --cap-add SYS_PTRACE tcpview-cli:fedora
```

Natively on Fedora:

```bash
sudo dnf install rpm-build rpmdevtools cmake gcc-c++ ncurses-devel desktop-file-utils
rpmdev-setuptree
version=$(rpmspec -q --srpm --qf '%{version}' rpm/tcpview-cli.spec)
git archive --prefix=tcpview-cli-$version/ -o ~/rpmbuild/SOURCES/tcpview-cli-$version.tar.gz HEAD
rpmbuild -ba rpm/tcpview-cli.spec
```

Optional runtime tools: `sudo` (F2), `whois` (F4).

## License

GPL-3.0-or-later, see [LICENSE](LICENSE).
