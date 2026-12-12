"""Read-only stdio MCP check for an already owned DevBench test session."""
import argparse
import json
import os
import subprocess
import threading
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("--root", default=os.getenv("SPS_MO2_ROOT"), help="MO2 instance root")
parser.add_argument("--bridge", type=Path, help="Override the shared bridge executable")
parser.add_argument("--profile", required=True)
parser.add_argument("--mo2", required=True)
parser.add_argument("--game", required=True)
parser.add_argument("--lease", default=os.getenv("SPS_LEASE_ID"))
args = parser.parse_args()
if not args.root or not args.lease:
    parser.error("Set SPS_MO2_ROOT and SPS_LEASE_ID or supply --root and --lease.")
root = Path(args.root).resolve(strict=True)
bridge = args.bridge or root / "TOOLS" / "devbench-bridge" / "devbench-bridge.exe"
session = Path(__file__).resolve().with_name("session.ps1")
cmd = ["powershell.exe", "-NoProfile", "-File", str(session), "Probe", "-Root", str(root), "-Profile", args.profile,
       "-LockId",args.lease,"-Mo2ProcessId",args.mo2,"-ExpectedGame",args.game,"-Readiness"]
try:
    check = subprocess.run(cmd,stdout=subprocess.PIPE,timeout=35)
except subprocess.TimeoutExpired:
    raise SystemExit("Probe timed out") from None
if check.returncode:
    raise SystemExit("Probe failed")
report = json.loads(check.stdout)
if report["status"] != "connected" or not report["controlsReady"]:
    raise SystemExit("Waiting for controls")
with subprocess.Popen([str(bridge.resolve(strict=True)), "--game", "se"],
                      stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                      encoding="utf-8") as p:
    def rpc(method, params, index=None):
        body = dict(jsonrpc="2.0", method=method, params=params)
        if index is not None:
            body["id"] = index
        print(json.dumps(body),file=p.stdin,flush=True)
        if index is None:
            return
        for line in p.stdout:
            response = json.loads(line)
            if response.get("id") == index:
                return response["result"]
        raise RuntimeError("bridge closed unexpectedly")

    limit = threading.Timer(30, p.terminate)
    limit.start()
    try:
        hello = rpc("initialize", {"protocolVersion":"2025-03-26", "capabilities":{},
                                   "clientInfo":{"name":"sps-check", "version":"1.0"}}, 1)
        rpc("notifications/initialized", {})
        tools = rpc("tools/list", {}, 2)["tools"]
        tool = next(t for t in tools if t["name"]=="sps_input")
        results = {}
        for index,action in enumerate(("capabilities","status"),3):
            result=rpc("tools/call",{"name":"sps_input", "arguments":{"action":action}},index)
            data=json.loads(result["content"][0]["text"])
            if (not data.get("ok") or not data["ready"] or data["pid"] != report["gameProcessId"]
                    or data["contract"] != 1 or data["devbenchBuild"] != report["controlsHost"]
                    or data["version"] != report["controlsVersion"]
                    or data.get("runtime") != report.get("controlsRuntime")):
                raise RuntimeError("Expected live controls for this game")
            results[action] = data["polls"]
        print(json.dumps(dict(server=hello["serverInfo"],tool=tool["name"],polls=results,
                              host=data["devbenchBuild"],version=data["version"],
                              runtime=data.get("runtime"),held=data["held"])))
    finally:
        limit.cancel()
        p.stdin.close()
        try:
            p.wait(timeout=3)
        except subprocess.TimeoutExpired:
            p.terminate()
