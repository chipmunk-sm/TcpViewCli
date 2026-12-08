# Security Policy

## Supported versions

Only the latest release and the `main` branch receive security fixes.

| Version        | Supported |
|----------------|-----------|
| latest release | yes       |
| `main`         | yes       |
| older releases | no        |

## Reporting a vulnerability

Please do not open a public issue or pull request for a security problem.

Report it privately through GitHub:
[Report a vulnerability](https://github.com/chipmunk-sm/TcpViewCli/security/advisories/new)
(Security tab, "Report a vulnerability").

Include the version or commit, the distribution and kernel, the steps to reproduce and what an
attacker gains. A proof of concept helps, but please do not test against systems you do not own.

This is a project maintained in spare time. Expect an acknowledgement within 14 days. Confirmed
problems are fixed in `main` first, then in a release, and published as a GitHub security advisory.
Reports that are declined get a short explanation.

## Scope

Of particular interest:

- the root helper: `tcpview-cli --root-helper` started through `sudo`, the FIFO between the helper
  and the user process, and anything that lets another local user read or inject snapshot data;
- parsing of `/proc` and netlink data;
- files written by the program: Record logs, exports, the configuration file;
- commands started by the program (`sudo`, `whois`, `kill`).

Out of scope: problems that need root already, information that any local user can read from
`/proc` anyway, and denial of service by flooding the machine with sockets.

## Contributions

The project does not accept outside code contributions. Security reports are welcome.
