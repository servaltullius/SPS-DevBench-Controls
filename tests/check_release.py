"""Check the current source snapshot and a known DLL or MO2 package."""
import argparse
import hashlib
import json
import re
import subprocess
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BASE = json.loads((ROOT / "docs/build-v1.1.0.json").read_text(encoding="utf-8-sig"))
LEGACY = json.loads((ROOT / "docs/verified-v1.0.0.json").read_text(encoding="utf-8-sig"))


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
    require(sources == BASE["source_sha256"], "current source files")
    for path, expected in BASE["build_sha256"].items():
        require(digest((ROOT / path).read_bytes()) == expected, path)
    targets = re.findall(r"SKSE::RUNTIME_SSE_([0-9_]+)", (ROOT / "src/Runtime.h").read_text())
    require([v.replace("_", ".") for v in targets] == BASE["runtimes"], "runtime list")
    require(set(BASE["game_tested_runtimes"]) <= set(BASE["runtimes"]), "tested runtimes")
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
                dlls = [name for name in z.namelist() if name.lower().endswith(".dll")]
                require(dlls == ["SKSE/Plugins/SPSControls.dll"], "single DLL package layout")
                data = z.read("SKSE/Plugins/SPSControls.dll")
                if digest(data) == BASE["plugin_sha256"]:
                    path = "docs/SPSControls/build-v1.1.0.json"
                    require(z.namelist().count(path) == 1, "packaged build record")
                    require(json.loads(z.read(path)) == BASE, "packaged build record")
        else:
            data = args.artifact.read_bytes()
        record = LEGACY if digest(data) == LEGACY["plugin_sha256"] else BASE
        require(digest(data) == record["plugin_sha256"], "recorded DLL")
        tested = [LEGACY["runtime"]] if record is LEGACY else record["game_tested_runtimes"]
        print(f"v{record['version']} DLL hash matched. In-game checks: {', '.join(tested) or 'none'}")


if __name__ == "__main__":
    main()
