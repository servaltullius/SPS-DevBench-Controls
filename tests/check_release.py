"""Verify the frozen source snapshot. Optionally compare a game-tested DLL or MO2 package."""
import argparse
import hashlib
import json
import subprocess
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BASE = json.loads((ROOT / "docs/verified-v1.0.0.json").read_text(encoding="utf-8-sig"))


def digest(data):
    return hashlib.sha256(data).hexdigest().upper()


def require(ok, label):
    if not ok:
        raise SystemExit("Mismatch: " + label)


def git(directory, *args):
    return subprocess.check_output(["git", "-C", str(directory), "rev-parse", *args], text=True).strip()


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--artifact", type=Path)
    args = p.parse_args()
    sources = {f.relative_to(ROOT).as_posix():digest(f.read_bytes()) for f in (ROOT / "src").rglob("*") if f.is_file()}
    require(sources == BASE["source_sha256"], "v1.0.0 source files")
    require(git(ROOT, ":lib/commonlibsse-ng")==BASE["commonlib"], "CommonLib pin")
    lib = ROOT / "lib/commonlibsse-ng"
    if (lib / ".git").exists():
        require(git(lib, "HEAD")==BASE["commonlib"], "CommonLib checkout")
        require(git(lib, "HEAD:extern/openvr")==BASE["openvr"], "OpenVR pin")
        if (lib / "extern/openvr/.git").exists():
            require(git(lib / "extern/openvr", "HEAD")==BASE["openvr"], "OpenVR checkout")
    print(f"v{BASE['version']}: {len(sources)} source files verified")
    if args.artifact:
        if args.artifact.suffix.lower() == ".zip":
            with zipfile.ZipFile(args.artifact) as z:
                data = z.read("SKSE/Plugins/SPSControls.dll")
        else:
            data = args.artifact.read_bytes()
        require(digest(data)==BASE["plugin_sha256"], "original tested DLL")
        print("Game-tested DLL verified")


if __name__ == "__main__":
    main()
