"""Optional offline checks for local Windows Skyrim installations. Requires pefile."""
import argparse
import re
import subprocess
from pathlib import Path

import pefile

SHARED = Path("G:/skyrim-build")
ROOT = SHARED / "SPS-DevBench-Controls" if SHARED.is_dir() else Path(__file__).resolve().parents[1]
BUILD = ROOT / "build/windows/x64/releasedbg"


def check_plugin():
    with pefile.PE(str(BUILD / "SPSControls.dll"), fast_load=True) as pe:
        pe.parse_data_directories([pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_EXPORT"]])
        exports = {e.name: e.address for e in pe.DIRECTORY_ENTRY_EXPORT.symbols}
        for key in (b"SKSEPlugin_Query", b"SKSEPlugin_Version", b"SKSEPlugin_Load"):
            if key not in exports:
                raise SystemExit(f"Missing {key.decode()}")
        decl = exports[b"SKSEPlugin_Version"]
        # SKSE PluginVersionData fields versionIndependenceEx and versionIndependence.
        if pe.get_dword_at_rva(decl + 0x304) & 3 != 3 or not pe.get_dword_at_rva(decl + 0x308) & 1:
            raise SystemExit("Check the SKSE structure and Address Library flags")


def check_exe(path, tables):
    with pefile.PE(str(path), fast_load=True) as pe:
        pe.parse_data_directories([pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_RESOURCE"]])
        version = next(t.entries[b"ProductVersion"].decode() for info in pe.FileInfo
                       for f in info if f.Key == b"StringFileInfo" for t in f.StringTable)
        if version not in tables:
            raise SystemExit(f"Unrecognized runtime {version}")
        table = tables[version]
        section = pe.get_section_by_rva(table)
        if not section or not section.Name.startswith(b".rdata"):
            raise SystemExit(f"{version} keyboard table outside .rdata")
        # BSIInputDevice::Poll is the third virtual function in the pinned SDK.
        target = pe.get_qword_at_rva(table + 2 * 8) - pe.OPTIONAL_HEADER.ImageBase
        code = pe.get_section_by_rva(target)
        if not code or not code.Characteristics & 0x20000000:
            raise SystemExit(f"{version} unexpected keyboard poll entry")
        print(f"{version} keyboard table and Poll slot OK (file only)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path, help="Folder with the Address Library .bin files")
    parser.add_argument("exe", type=Path, nargs="+", help="SkyrimSE.exe files to inspect")
    args = parser.parse_args()
    check_plugin()
    result = subprocess.check_output([str(BUILD / "runtime-tests.exe"), str(args.library)], text=True)
    tables = {v: int(addr, 16) for v, addr in re.findall(
        r"^([\d.]+) queue=\S+ keyboard=(0x[\da-f]+) ", result, re.MULTILINE)}
    for path in args.exe:
        check_exe(path, tables)


if __name__ == "__main__":
    main()
