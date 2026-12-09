import os
import re
import subprocess
import sys

ALLOWED_PREFIXES = (
    "https://github.com/chipmunk-sm/TcpViewCli/",
    "https://copr.fedorainfracloud.org/coprs/chipmunk-sm/TcpViewCli/",
)

FENCE = re.compile(r"^ {0,3}(```|~~~).*?^ {0,3}\1[^\n]*$", re.M | re.S)
INLINE_CODE = re.compile(r"(`+)(?:(?!\1).)+?\1", re.S)
COMMENT = re.compile(r"<!--.*?-->", re.S)
INLINE_IMAGE = re.compile(r"!\[(?:[^\]\\]|\\.)*\]\(\s*(<[^>]*>|[^)\s]*)")
REF_IMAGE = re.compile(r"!\[((?:[^\]\\]|\\.)*)\](?:\[((?:[^\]\\]|\\.)*)\])?")
REF_DEF = re.compile(r"^ {0,3}\[((?:[^\]\\]|\\.)+)\]:\s*(<[^>]*>|\S+)", re.M)
TAG = re.compile(r"<\s*([a-zA-Z][\w:-]*)\b([^>]*)>", re.S)
ATTR = re.compile(r"([\w:-]+)\s*=\s*(\"[^\"]*\"|'[^']*'|[^\s>]+)", re.S)
MEDIA_TAGS = {"img", "source", "image", "video", "audio", "iframe", "object", "embed", "input", "track", "use", "feimage"}
MEDIA_ATTRS = {"src", "srcset", "href", "xlink:href", "data", "poster", "background"}
SVG_EXTERNAL = re.compile(r"(?:href\s*=\s*[\"']?\s*|url\(\s*[\"']?\s*|@import\s+(?:url\(\s*)?[\"']?\s*)((?:[a-zA-Z][\w+.-]*:|//)[^\"')\s>]*)", re.I)


def tracked(patterns):
    out = subprocess.run(["git", "ls-files", "-z", "--"] + patterns, check=True, capture_output=True).stdout
    return [p for p in out.decode("utf-8").split("\0") if p]


def normalize_ref(label):
    return " ".join(label.lower().split())


def strip_code(text):
    text = COMMENT.sub("", text)
    text = FENCE.sub("", text)
    return INLINE_CODE.sub("", text)


def srcset_urls(value):
    return [part.strip().split()[0] for part in value.split(",") if part.strip()]


def image_targets(text):
    text = strip_code(text)
    targets = []
    for match in INLINE_IMAGE.finditer(text):
        targets.append(match.group(1).strip("<>"))
    definitions = {normalize_ref(m.group(1)): m.group(2).strip("<>") for m in REF_DEF.finditer(text)}
    for match in REF_IMAGE.finditer(text):
        end = match.end()
        if end < len(text) and text[end] == "(" and match.group(2) is None:
            continue
        label = match.group(2) if match.group(2) else match.group(1)
        url = definitions.get(normalize_ref(label))
        if url is not None:
            targets.append(url)
    for tag in TAG.finditer(text):
        name = tag.group(1).lower()
        for attr in ATTR.finditer(tag.group(2)):
            key = attr.group(1).lower()
            value = attr.group(2).strip("\"'")
            if key == "style" and "url(" in value.lower():
                targets.extend(re.findall(r"url\(\s*[\"']?([^\"')]+)", value, re.I))
            elif name in MEDIA_TAGS and key in MEDIA_ATTRS:
                targets.extend(srcset_urls(value) if key == "srcset" else [value])
    return targets


def check_target(path, url, problems):
    url = url.strip()
    if not url:
        return
    if url.startswith(ALLOWED_PREFIXES) and ".." not in url and "%2e" not in url.lower():
        return
    if re.match(r"^[a-zA-Z][\w+.-]*:", url) or url.startswith("//") or url.startswith("\\\\"):
        problems.append(f"{path}: image from outside the repository: {url}")
        return
    local = os.path.normpath(os.path.join(os.path.dirname(path), url.split("#")[0].split("?")[0]))
    if local.startswith(".."):
        problems.append(f"{path}: image path leaves the repository: {url}")


def check_svg(path, problems):
    with open(path, encoding="utf-8", errors="replace") as handle:
        text = handle.read()
    for match in SVG_EXTERNAL.finditer(text):
        url = match.group(1)
        if url.startswith("#") or url.startswith(ALLOWED_PREFIXES):
            continue
        problems.append(f"{path}: SVG references external content: {url}")
    if re.search(r"<\s*script\b", text, re.I) or re.search(r"\son\w+\s*=", text, re.I):
        problems.append(f"{path}: SVG contains a script or an event handler")


def main():
    problems = []
    for path in tracked(["*.md", "*.markdown", "*.html", "*.htm"]):
        with open(path, encoding="utf-8", errors="replace") as handle:
            text = handle.read()
        for url in image_targets(text):
            check_target(path, url, problems)
    for path in tracked(["*.svg"]):
        check_svg(path, problems)
    for problem in problems:
        safe = problem.replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")
        print(f"::error::{safe}")
    if problems:
        print(f"{len(problems)} problem(s). Images may come only from the repository itself or from: "
              + ", ".join(ALLOWED_PREFIXES))
        return 1
    print("Images OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
