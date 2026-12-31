"""Show which installed versions the game would offer each published Windows update to.

  python tools/Check-Release-Update.py                       every published release
  python tools/Check-Release-Update.py --installed 1.21      what a player on 1.21 is offered

Run it right after publishing. It applies the same rules as development-source/windows-launchers/Update.cs
and exits with an error when the newest release would not reach anyone.
"""
import argparse
import json
import re
import sys
from urllib.request import Request, urlopen

ASSET = "SaberTrials-Windows-Update.exe"
REPOSITORY = "cyberz0mb/SaberTrials"
PREFIX = "Windows update from "


def number(text):
    parts = tuple(map(int, text.split(".")))
    return parts + (-1,) * (4 - len(parts))   # like .NET, 2.0 sorts before 2.0.0


def check(release):
    """Return (version, starting versions, problem)."""
    tag = re.fullmatch(r"(?:v|v?beta-)?(\d+\.\d+(?:\.\d+){0,2})", release.get("tag_name") or "", re.I)
    if not tag:
        return None, [], "The tag is not a version number such as v2.0."
    version = tag[1]
    if release.get("draft"):
        return version, [], "It is still a draft."
    asset = next((a for a in release.get("assets") or [] if a.get("name") == ASSET), None)
    if not asset:
        return version, [], f"{ASSET} is not attached."
    expected = f"https://github.com/{REPOSITORY}/releases/download/{release['tag_name']}/{ASSET}"
    if asset.get("state") != "uploaded" or not 0 < asset.get("size", 0) < 2 << 30:
        return version, [], "The attached installer is incomplete."
    if asset.get("browser_download_url") != expected:
        return version, [], "The installer has an unexpected download address."
    if not re.fullmatch(r"sha256:[0-9a-fA-F]{64}", asset.get("digest") or ""):
        return version, [], "GitHub lists no SHA-256 digest for the installer."
    label = asset.get("label") or ""
    versions = [v.strip() for v in label[len(PREFIX):].split(",")] if label.startswith(PREFIX) else []
    versions = [v for v in versions if re.fullmatch(r"\d+\.\d+(?:\.\d+){0,2}", v) and number(v) < number(version)]
    if not versions:
        return version, [], f'The installer label is "{label}". It must list versions, such as "{PREFIX}1.20, 1.21".'
    return version, versions, ""


def offered(releases, installed):
    found = [(number(v), v) for v, sources, _ in map(check, releases) if v and installed in sources]
    return max(found)[1] if found else None


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--installed", help="A version that players have now")
    parser.add_argument("--feed", help="Read releases from this JSON file instead of GitHub")
    args = parser.parse_args()
    if args.feed:
        with open(args.feed, encoding="utf-8") as file:
            releases = json.load(file)
    else:
        address = f"https://api.github.com/repos/{REPOSITORY}/releases?per_page=100"
        with urlopen(Request(address, headers={"User-Agent": "SaberTrials-Release-Check"}), timeout=30) as reply:
            releases = json.load(reply)
    results = [r for r in map(check, releases) if r[0]]
    results.sort(key=lambda r: number(r[0]), reverse=True)
    for version, sources, problem in results:
        print(f"{version}: " + (f"offered to {', '.join(sources)}" if sources else f"offered to nobody. {problem}"))
    if args.installed:
        best = offered(releases, args.installed)
        print(f"A player on {args.installed} is offered {best or 'nothing'}.")
        return 0 if best else 1
    return 0 if results and results[0][1] else 1


if __name__ == "__main__":
    sys.exit(main())
