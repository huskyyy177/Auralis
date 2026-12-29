"""Small synchronous MCP client and command-line examples for Auralis.

Requires Python 3.9+ on Windows, with no third-party modules. Calling Client()
attaches to the desktop by default. The command-line examples default to a
silent private library. No example starts playback or captures a microphone.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import time


def find_bridge():
    folder = Path(__file__).resolve().parent.parent
    for root in (folder, folder / "Auralis"):
        path = root / "AuralisMcp.exe"
        if path.is_file():
            return path
    raise FileNotFoundError("Pass the full path of AuralisMcp.exe with --exe")


class Client:
    """One stdio connection. Use a single caller at a time."""

    def __init__(self, exe=None, data=None, standalone=False):
        env = os.environ.copy()
        if data:
            env["AURALIS_DATA_DIR"] = str(Path(data).resolve())
        args = [str(Path(exe).resolve() if exe else find_bridge())]
        if standalone:
            args.append("--standalone")
        self.proc = subprocess.Popen(
            args, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            env=env, encoding="utf-8", creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0)
        )
        self.seq = 0
        try:
            self.server = self.request("initialize", {
                "protocolVersion": "2025-11-25",
                "capabilities": {},
                "clientInfo": {"name": "auralis-example", "version": "1.3.0"}
            })
            self.request("notifications/initialized", notification=True)
        except BaseException:
            self.close()
            raise

    def request(self, method, params=None, notification=False):
        self.seq += 1
        req = {"jsonrpc": "2.0", "method": method, "params": params or {}}
        if not notification:
            req["id"] = self.seq
        line = json.dumps(req, ensure_ascii=False, allow_nan=False, separators=(",", ":"))
        self.proc.stdin.write(line + "\n")
        self.proc.stdin.flush()
        if notification:
            return None
        line = self.proc.stdout.readline()
        if not line:
            raise RuntimeError(f"MCP server exited ({self.proc.poll()})")
        reply = json.loads(line)
        if reply.get("id") != self.seq or reply.get("jsonrpc") != "2.0":
            raise RuntimeError("Unexpected JSON-RPC response")
        if "error" in reply:
            raise RuntimeError(reply["error"])
        return reply["result"]

    def call(self, op, **args):
        """Use call('report', source='track') for auralis_report."""
        name = op if op.startswith("auralis_") else "auralis_" + op
        result = self.request("tools/call", {"name": name, "arguments": args})
        if result.get("isError"):
            raise RuntimeError(result["structuredContent"])
        return result["structuredContent"]

    def wait(self, started, timeout=600):
        """Resolve a job or return an immediate result. Timeout does not cancel a desktop job."""
        clock = time.monotonic()
        while started.get("active"):
            elapsed = time.monotonic() - clock
            if timeout is not None and elapsed > timeout:
                raise TimeoutError(started)
            time.sleep(.08 if elapsed < 1 else .4)
            started = self.call("jobs", ticket=started["ticket"])
        if started.get("cancelled") or started.get("error"):
            raise RuntimeError(started)
        return started

    def run(self, op, timeout=600, **args):
        return self.wait(self.call(op, **args), timeout=timeout)

    def rows(self, op="report", **args):
        """Iterate a table without duplicating pages. Include the source ticket if available."""
        args.setdefault("limit", 256)
        while True:
            page = self.call(op, **args)
            yield from page["rows"]
            if "nextOffset" not in page:
                break
            args["offset"] = page["nextOffset"]

    def open(self, path, destination="current"):
        return self.run("open", paths=[str(Path(path).resolve(strict=True))], destination=destination)

    def close(self):
        if self.proc.stdin.closed:
            return
        try:
            self.proc.stdin.close()
            code = self.proc.wait(timeout=25)
            if code:
                raise RuntimeError(f"MCP bridge exit code {code}")
        finally:
            self.proc.stdout.close()

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc, tb):
        self.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, help="Override the local AuralisMcp.exe path")
    parser.add_argument("--data", type=Path, help="Private data root for standalone mode")
    parser.add_argument("--desktop", action="store_true", help="Attach to the enabled Auralis desktop")
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("status", help="Inspect permissions and session state")
    track = commands.add_parser("track", help="Read full-track and spatial metrics")
    track.add_argument("file", type=Path)
    track.add_argument("--ambix", action="store_true", help="Interpret a 4-channel AmbiX file as ACN/SN3D")
    pair = commands.add_parser("compare", help="Estimate sub-sample timing, clock drift and perceptual differences")
    pair.add_argument("reference", type=Path)
    pair.add_argument("test", type=Path)
    pair.add_argument("--drift", choices=("fixed", "linear", "nonlinear"), default="linear")
    pair.add_argument("--polarity", choices=("detect", "correct", "invert"), default="detect")
    pair.add_argument("--peaq", choices=("off", "basic", "advanced"), default="basic")
    pair.add_argument("--raw-levels", action="store_true", help="Do not apply loudness matching")
    pair.add_argument("--export-null", action="store_true", help="Write an aligned A minus B float WAV")
    room = commands.add_parser("room", help="Analyze a measured impulse response, without applying EQ")
    room.add_argument("file", type=Path)
    room.add_argument("--duration", type=float, default=5, help="Window in seconds, up to 30")
    args = parser.parse_args()
    if args.desktop and args.data:
        parser.error("--data is only available in standalone mode")
    with Client(args.exe, args.data, standalone=not args.desktop) as client:
        state = client.call("status")
        if args.command == "status":
            return state
        if not state["permissions"]["import"]:
            raise RuntimeError("Enable local audio import in Settings > AI control (MCP)")
        if args.command == "compare":
            client.open(args.reference, "A")
            client.open(args.test, "B")
            job = client.run("compare", drift=args.drift, polarity=args.polarity,
                             match=not args.raw_levels, peaq=args.peaq)
            data = client.call("report", source="compare", ticket=job["ticket"])
            data["anchors"] = list(client.rows(source="compare", table="anchors", ticket=job["ticket"]))
            if args.export_null:
                data["export"] = client.run("export", source="residual", ticket=job["ticket"])
            return data
        client.open(args.file)
        if args.command == "room":
            job = client.run("measure", method="impulse", channel=1, duration=args.duration)
            return client.call("report", source="measure", ticket=job["ticket"])
        job = client.run("analyze", scope="track", ambix=args.ambix)
        return client.call("report", source="track", ticket=job["ticket"])


if __name__ == "__main__":
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    try:
        print(json.dumps(main(), ensure_ascii=False, indent=2))
    except (OSError, RuntimeError) as error:
        sys.exit(str(error))
