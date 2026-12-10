# AGENTS.md

Guide for coding agents and contributors working on `tcpview-cli`.

## Rules

- Repository language is English: code, identifiers, UI strings, docs, commit messages.
- No comments in source code (`//`, `/* */`). Explain things in this file or in the local `memory/`.
- Linux only. Do not add portability layers for other systems.
- No Qt and no other GUI toolkit. Dependencies: C++17 standard library, POSIX, ncursesw.
- Do not commit or push unless the maintainer asks for it explicitly.
- No co-author or attribution lines in commit messages.
- `old/` holds the original Qt project and the first console attempt. It is ignored by git and is
  reference material only; never build from it or edit it.

## Build and check

The development host may be Windows, builds are checked in Docker:

```bash
docker build --target build -t tcpview-cli:build .
docker build -t tcpview-cli:dev .
docker build --target deb -o dist .
docker run --rm --net=host --pid=host --cap-add SYS_PTRACE tcpview-cli:dev --once -v processes
docker build -f Dockerfile.fedora -t tcpview-cli:fedora .
docker build -f Dockerfile.fedora --target rpm -o dist .
```

Packaging: `debian/` for Debian and Ubuntu, `rpm/tcpview-cli.spec` for Fedora (45 is the minimum
that is checked, `Dockerfile.fedora` takes `--build-arg FEDORA_VERSION=`). `data/` holds the
desktop menu entry (`Terminal=true`) and the icon, installed by CMake as
`share/applications/tcpview-cli.desktop` and `share/icons/hicolor/scalable/apps/tcpview-cli.svg`;
the spec lists both and runs `desktop-file-validate` in `%check`; the `deb` target of
`Dockerfile` builds the Debian package with `dpkg-buildpackage`, validates the desktop entry and
checks that the icon is packaged (CI runs it in `Ubuntu build`). Ubuntu packages are
also built by a Launchpad recipe (Jammy and newer) from `main`; it takes the upstream version
from `debian/changelog` and adds `-0~<time>`. Fedora packages are built by Copr from `main`
(SCM source, build method `make srpm`): `.copr/Makefile` packs `git archive HEAD` into the
`Source0` tarball and builds the SRPM. When `HEAD` is not the `v<version>` tag, the `Release` of
the built copy becomes `0.<commit time>.git<hash>`, so snapshots sort before the release.
Try it locally in a `fedora` container: `make -f .copr/Makefile srpm outdir=/tmp/srpm`.

## Versioning

The version is `MAJOR.MINOR.PATCH` and lives in three places that must be equal:

- `CMakeLists.txt`: `project(tcpview-cli VERSION x.y.z)`, compiled into `--version` and help;
- `debian/changelog`: first entry `tcpview-cli (x.y.z-1)`;
- `rpm/tcpview-cli.spec`: `Version: x.y.z`, `Release: 1%{?dist}` and a first `%changelog` entry
  ending with `- x.y.z-1`.

`PATCH` for fixes, `MINOR` for new features, options or views, `MAJOR` when the configuration
file, the Record log or the export formats change incompatibly. The Debian revision and the RPM
release go back to `1` with every new version and grow only for packaging changes.

Release steps:

1. One pull request changes the version in all three files and adds the changelog entries
   (`dch -v x.y.z-1` or by hand, same text in both changelogs).
2. After it is merged, tag the merge commit on `main` with an annotated tag `vx.y.z`
   (`git tag -a vx.y.z -m "tcpview-cli x.y.z"`, `git push origin vx.y.z`), optionally create a
   GitHub release from it. Tags are never moved or reused.
3. Launchpad picks up `main` by itself; packages built between releases sort before the release
   with the same version (`x.y.z-0~...` < `x.y.z-1`).

`Version check` (`.github/scripts/check_version.py`) fails when the three files disagree, when the
RPM `Release` differs from its newest `%changelog` entry, and on a tag push when the tag is not
`v` plus the version.

GitHub Actions (`.github/workflows/build.yml`) runs the same Docker builds on every pull request,
on `main` and on `v*` tags; the jobs `Image check`, `Version check`, `Ubuntu build` and
`Fedora build` are the required status checks of the branch ruleset, so keep these job names
stable. `Image check`
(`.github/scripts/check_images.py`) fails when Markdown, HTML or SVG files load images or other
content from outside the repository; the only allowed absolute prefixes are this repository on
github.com and this project on Copr (status badges). Local Markdown previews load images directly, so external images
would leak the reader's address. Actions are pinned by commit SHA, Dependabot
updates them.

Both Docker builds use `-DTCPVIEW_WERROR=ON`: the code must compile without warnings.
They also build with `-DTCPVIEW_TESTS=ON` and run `ctest`. `tests/source_check.cpp` compares the
netlink `sock_diag` dump with `/proc/net` on the build host (keys, state, inode, uid) and prints
the listing time of both; it exits 77 (skipped) when netlink is not available.
Interactive checks can be scripted with `tmux` inside a container
(`tmux new-session -d`, `tmux send-keys`, `tmux capture-pane -p`).
The `sudo` helper needs a real controlling terminal: start `tmux` as the test user,
not through `su -c`, which detaches the terminal.

## Architecture

```
src/
  core/     text, paths, JSON, subprocess helpers - no project knowledge
  collect/  reading the system into a Snapshot
  enrich/   lookups that decorate data: DNS resolver, service names, user names
  model/    views over a Snapshot as generic tables
  output/   CSV / JSON / text export of a table, Record log of connection events
  ui/       terminal frontend
  app/      configuration, command line, snapshot mode, main
```

Dependencies point down only: `app -> ui -> model -> enrich/collect -> core`.
`collect` and `model` never include ncurses; only `ui/terminal.cpp` does.

### Collect pipeline

`collect/scanner.cpp` builds a `Snapshot` (`collect/types.h`) in stages:

1. `proc_reader::readSystemInfo` - load, uptime, memory, hostname
2. `net_reader::readInetSockets` - `/proc/net/{tcp,udp,raw}{,6}`
3. `net_reader::readUnixSockets` - `/proc/net/unix`
4. `proc_reader::readProcesses` - `/proc/<pid>/stat`, owner, `cmdline`
5. `fd_reader::readOpenFiles` - `/proc/<pid>/fd`, links are classified into `FileKind`
6. `scanner::linkSocketOwners` - socket inode to owning pids

While Record is on, `collect/net_sampler.cpp` lists only inet sockets every `record_interval_ms`
in its own thread (`InetLister` in `collect/sock_diag.cpp`: netlink dump for TCP and UDP,
`/proc/net` for RAW and as fallback). Between samples it drains kernel socket destroy events
(`SocketEventMonitor` in `collect/socket_events.cpp`), every `NetSample` carries the sockets
destroyed before its listing. `ConnectionsView::ingestSample` turns those that no sample saw into
`short` rows. Both sources format addresses with
`net_reader::formatAddress`, so `InetSocket::key()` is the same for both.

`collect/collector.cpp` runs the pipeline in a background thread and publishes
`std::shared_ptr<const Snapshot>`. With the root helper active the same pipeline runs in
`tcpview-cli --root-helper <fifo>` under `sudo`, the snapshot travels through the FIFO
using `collect/snapshot_codec.cpp` (tab separated lines, `E` ends a snapshot).

### Model

- `model/table.h`: `Column`, `Cell` (text plus optional number for sorting and JSON), `Row`,
  `SortSpec`, `TextFilter`, generic filter and sort.
- `model/data_view.h`: base class of a view. A view receives snapshots (`ingest` keeps history,
  `buildRows` produces rows), exposes columns, toggles (`ViewToggle`: key, id, label, value),
  details text, the pid of a row and optional tree support (`treeColumn`, `setExpanded`, `reveal`).
- `model/view_factory.cpp`: list of views and their construction.
- Views: `ConnectionsView` (tracks sockets between snapshots, removed state, DNS),
  `ProcessView` (CPU usage from snapshot deltas, tree building in `query`),
  `FilesView` (scope to one pid, socket and pipe descriptions; updated lazily).

### Frontend

- `ui/terminal.*`: the only ncurses user. Normalized `InputEvent`, style ids, drawing primitives.
- `ui/theme.*`: style names to terminal styles, defaults and config overrides.
- `ui/keymap.*`: key bindings, command descriptions and the bottom bar are data tables.
  Help text is generated from them.
- `ui/widgets.*`: line editor and modal dialogs over the `DialogHost` interface.
- `ui/table_widget.*`: column layout, scrolling, selection, header hit testing for any view.
- `ui/app.*`: main loop, view switching, command execution.

## Common changes

- New column: add it to the view's `Columns` enum and `m_columns`, fill the cell in `buildRows`.
  Export, sorting, filtering and the column chooser pick it up automatically.
- New view switch: add a `ViewToggle` in the view constructor and read it with `toggleValue`.
  Help, persistence and the key handling are generic. Keep its key free of global bindings.
- New global command: add a `Command`, a `Binding`, a `CommandInfo`, handle it in `App::execute`.
- New view: derive from `DataView`, register it in `model/view_factory.cpp`, give it a style
  prefix and default colors in `ui/theme.cpp`. Tabs and number keys follow the factory order
  (`1`-`3` are bound in `ui/keymap.cpp`).
- New data source: add a reader in `collect/`, a field in `Snapshot`, encode it in
  `snapshot_codec.cpp` so the root helper delivers it too.

## Memory

`memory/` is local, not in the repository (it is listed in `.gitignore`). Where it exists, it keeps
project knowledge that is not visible in the code: decisions with reasons, history and the backlog.
Read it before larger changes and update it when a decision is made. Never commit it, and do not
put anything into tracked files that belongs only there.
