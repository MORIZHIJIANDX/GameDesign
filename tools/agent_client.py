#!/usr/bin/env python3
"""
PixelArad Engine - AI-Agent Python SDK & CLI
Supports both:
  1. Live HTTP JSON Control API (http://127.0.0.1:17777) while a human watches/plays
  2. Deterministic Headless/Interactive Stdio JSONL Subprocess mode (--agent-stdio)
"""
import argparse
import json
import subprocess
import sys
import urllib.request
from typing import Any, Dict, List, Optional


class PixelAradHttpClient:
    """Connects to a running PixelArad engine's localhost HTTP JSON API."""

    def __init__(self, base_url: str = "http://127.0.0.1:17777", timeout: float = 5.0):
        self.base_url = base_url.rstrip("/")
        self.timeout = timeout

    def _get(self, path: str) -> Dict[str, Any]:
        req = urllib.request.Request(f"{self.base_url}{path}", method="GET")
        with urllib.request.urlopen(req, timeout=self.timeout) as resp:
            return json.loads(resp.read().decode("utf-8"))

    def _post(self, path: str, payload: Dict[str, Any]) -> Dict[str, Any]:
        data = json.dumps(payload).encode("utf-8")
        req = urllib.request.Request(
            f"{self.base_url}{path}",
            data=data,
            headers={"Content-Type": "application/json"},
            method="POST",
        )
        with urllib.request.urlopen(req, timeout=self.timeout) as resp:
            return json.loads(resp.read().decode("utf-8"))

    def health(self) -> Dict[str, Any]:
        return self._get("/health")

    def schema(self) -> Dict[str, Any]:
        return self._get("/schema")

    def state(self) -> Dict[str, Any]:
        return self._get("/state")

    def cmd(self, name: str, **args: Any) -> Dict[str, Any]:
        return self._post("/cmd", {"cmd": name, "args": args})

    def capture(self, path: str, mode: str = "swapchain") -> Dict[str, Any]:
        return self.cmd("capture_screenshot", path=path, mode=mode)


class PixelAradStdioSession:
    """Launches PixelAradDemo.exe in --agent-stdio mode for zero-port deterministic AI control."""

    def __init__(self, exe_path: str, headless: bool = True, extra_args: Optional[List[str]] = None):
        args = [exe_path, "--agent-stdio"]
        if headless:
            args.append("--headless")
        if extra_args:
            args.extend(extra_args)
        self.proc = subprocess.Popen(
            args,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            bufsize=1,
        )
        banner_line = self.proc.stdout.readline()
        self.banner = json.loads(banner_line) if banner_line else {}

    def cmd(self, name: str, **args: Any) -> Dict[str, Any]:
        assert self.proc.stdin and self.proc.stdout
        self.proc.stdin.write(json.dumps({"cmd": name, "args": args}) + "\n")
        self.proc.stdin.flush()
        line = self.proc.stdout.readline()
        return json.loads(line) if line else {"ok": False, "error": "EOF"}

    def close(self) -> None:
        if self.proc.poll() is None:
            try:
                self.cmd("quit")
            except Exception:
                pass
            self.proc.wait(timeout=5)


def main() -> int:
    parser = argparse.ArgumentParser(description="PixelArad AI-Agent Control CLI")
    parser.add_argument("--url", default="http://127.0.0.1:17777", help="Engine HTTP Agent URL")
    sub = parser.add_subparsers(dest="action", required=True)
    sub.add_parser("health")
    sub.add_parser("schema")
    sub.add_parser("state")
    p_cmd = sub.add_parser("cmd")
    p_cmd.add_argument("name", help="Command name (e.g. equip_loadout, set_camera, capture_screenshot)")
    p_cmd.add_argument("--args", default="{}", help="JSON object string of arguments")

    ns = parser.parse_args()
    cli = PixelAradHttpClient(ns.url)
    if ns.action == "health":
        out = cli.health()
    elif ns.action == "schema":
        out = cli.schema()
    elif ns.action == "state":
        out = cli.state()
    else:
        out = cli.cmd(ns.name, **json.loads(ns.args))
    print(json.dumps(out, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    sys.exit(main())
