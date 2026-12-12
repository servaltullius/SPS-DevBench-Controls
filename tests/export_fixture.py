"""Extract only the values used by the two historical v1.0.0 regression tests."""
import json
import math
import sys
from pathlib import Path

from check_run import check, read


def export(source, dest):
    check(source)
    original = read(source / "readings.json")
    trace = read(source / "trace.json")["activityEvents"]
    rows = []
    origin = None
    for record in original:
        if "label" in record:
            camera = record["camera"]
            snapshot = {k: record[k] for k in ("label", "keyboard", "controls", "host", "held")}
            snapshot["menus"] = [v for v in record["menus"] if v in {"TweenMenu", "InventoryMenu", "HUD Menu"}]
            snapshot["camera"] = {k: camera[k] for k in ("camYaw", "camPitch", "pov") if k in camera}
            if camera.get("thirdPersonState"):
                snapshot["camera"]["thirdPersonState"] = {
                    "currentZoomOffset": camera["thirdPersonState"]["currentZoomOffset"]}
            rows.append(snapshot)
        elif "params" in record:
            request, result = record["params"], record["result"]
            # check(source) already checked the live PID. Do not export identifiers.
            row = {"params": {k: request[k] for k in ("action", "key") if k in request},
                   "result": {k: result[k] for k in ("ok", "held", "devbenchBuild", "ready")}}
            if "state" in result:
                pos = result["state"]["player"]["position"]
                if origin is None:
                    origin = pos
                row["distanceFromStart"] = round(math.dist(origin, pos), 3)
            rows.append(row)
        elif "inventory" in record:
            values = record["results"]
            rows.append({"inventory": True, "results": values[:2] + values[-2:]})
        elif "wsl" in record:
            rows.append({"wsl": bool(record["wsl"]["ready"])})
        elif "bridge" in record:
            rows.append({"bridge": record["check"]["tool"]})
    allowed = {"Look", "Click", "Cursor", "Zoom In", "Zoom Out", "Forward", "Strafe Right", "NextPage", "PrevPage"}
    selected = [e for e in trace if e.get("userEvent") in allowed]
    events = []
    for item in selected:
        event = {k:item[k] for k in ("device", "userEvent", "state") if k in item}
        event["frame"] = item["frame"] - selected[0]["frame"]
        events.append(event)
    dest.mkdir(parents=True, exist_ok=True)
    data = {"readings":rows, "trace":{"activityEvents":events}}
    for key, value in data.items():
        (dest / (key + ".json")).write_text(json.dumps(value, separators=(",", ":")) + "\n", encoding="utf-8")
    check(dest)


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 3:
        raise SystemExit("Usage: python tests/export_fixture.py <recording-dir> <fixture-dir>")
    export(Path(sys.argv[1]), Path(sys.argv[2]))
