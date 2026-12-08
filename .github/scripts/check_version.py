import os
import re
import sys

VERSION = re.compile(r"^\d+\.\d+\.\d+$")


def read(path):
    with open(path, encoding="utf-8") as handle:
        return handle.read()


def find(pattern, text, path, what, problems):
    match = re.search(pattern, text, re.M)
    if not match:
        problems.append(f"{path}: {what} not found")
        return None
    return match.groups()


def main():
    problems = []

    cmake = find(r"^\s*project\(\s*tcpview-cli\s+VERSION\s+(\S+)", read("CMakeLists.txt"),
                 "CMakeLists.txt", "project VERSION", problems)
    debian = find(r"\A\s*tcpview-cli \(([^)-]+)-([^)]+)\)", read("debian/changelog"),
                  "debian/changelog", "first entry", problems)
    spec_text = read("rpm/tcpview-cli.spec")
    spec_version = find(r"^Version:\s*(\S+)", spec_text, "rpm/tcpview-cli.spec", "Version", problems)
    spec_release = find(r"^Release:\s*([^%\s]+)", spec_text, "rpm/tcpview-cli.spec", "Release", problems)
    spec_log = find(r"^%changelog\s*\n\*[^\n]*\s-\s*(\S+)-(\S+)\s*$", spec_text,
                    "rpm/tcpview-cli.spec", "first %changelog entry", problems)

    if problems:
        return report(problems)

    version = cmake[0]
    if not VERSION.match(version):
        problems.append(f"CMakeLists.txt: version {version} is not MAJOR.MINOR.PATCH")
    sources = {
        "debian/changelog": debian[0],
        "rpm/tcpview-cli.spec Version": spec_version[0],
        "rpm/tcpview-cli.spec %changelog": spec_log[0],
    }
    for name, value in sources.items():
        if value != version:
            problems.append(f"{name}: {value}, CMakeLists.txt: {version}")
    if spec_log[1] != spec_release[0]:
        problems.append(f"rpm/tcpview-cli.spec: Release {spec_release[0]}, %changelog entry {spec_log[1]}")

    ref = os.environ.get("GITHUB_REF", "")
    if ref.startswith("refs/tags/"):
        tag = ref[len("refs/tags/"):]
        if tag != "v" + version:
            problems.append(f"tag {tag} does not match version {version} (expected v{version})")

    if problems:
        return report(problems)
    print(f"Version {version} (debian {debian[0]}-{debian[1]}, rpm {spec_version[0]}-{spec_release[0]})")
    return 0


def report(problems):
    for problem in problems:
        safe = problem.replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")
        print(f"::error::{safe}")
    return 1


if __name__ == "__main__":
    sys.exit(main())
