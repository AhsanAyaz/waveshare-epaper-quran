#!/usr/bin/env python3
"""Zero-dependency hot-reloading web server for the Waveshare 1.54" E-Paper C++ simulator."""

import argparse
import json
import os
import queue
import shutil
import subprocess
import sys
import threading
import time
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlparse

SIM_DIR = Path(__file__).resolve().parent
ROOT_DIR = SIM_DIR.parent
INCLUDE_DIR = ROOT_DIR / "include"
ASSETS_DIR = ROOT_DIR / "assets"
BUILD_DIR = SIM_DIR / ".build"
BIN_PATH = BUILD_DIR / ("epd_sim.exe" if os.name == "nt" else "epd_sim")
RUNNER_SRC = SIM_DIR / "sim_runner.cpp"
INDEX_HTML = SIM_DIR / "index.html"
SURAHS_JSON = ASSETS_DIR / "surahs_api.json"


def find_compiler() -> str:
    for cxx in ("g++", "clang++"):
        if shutil.which(cxx):
            return cxx
    raise RuntimeError("No C++ compiler found (install g++ or clang++).")


class SimManager:
    def __init__(self):
        self.cxx = find_compiler()
        self.lock = threading.Lock()
        self.proc: subprocess.Popen | None = None
        self.last_frame: dict | None = None
        self.build_error: str | None = None
        self.compile_ms: int = 0
        self.build_seq: int = 0
        self.subscribers: list[queue.Queue] = []
        self.sub_lock = threading.Lock()
        self._stop = threading.Event()

    def watched_files(self) -> list[Path]:
        files = [RUNNER_SRC]
        if INCLUDE_DIR.exists():
            files.extend(sorted(INCLUDE_DIR.glob("*.h")))
        return [p for p in files if p.exists()]

    def snapshot_mtimes(self) -> dict[str, int]:
        out = {}
        for p in self.watched_files():
            try:
                out[str(p)] = p.stat().st_mtime_ns
            except OSError:
                pass
        return out

    def subscribe(self) -> queue.Queue:
        q: queue.Queue = queue.Queue(maxsize=32)
        with self.sub_lock:
            self.subscribers.append(q)
        return q

    def unsubscribe(self, q: queue.Queue):
        with self.sub_lock:
            if q in self.subscribers:
                self.subscribers.remove(q)

    def broadcast(self, event: str, payload: dict):
        msg = f"event: {event}\ndata: {json.dumps(payload)}\n\n".encode("utf-8")
        with self.sub_lock:
            dead = []
            for q in self.subscribers:
                try:
                    q.put_nowait(msg)
                except queue.Full:
                    dead.append(q)
            for q in dead:
                self.subscribers.remove(q)

    def _kill_proc(self):
        if self.proc is not None:
            try:
                if self.proc.stdin:
                    self.proc.stdin.write("QUIT\n")
                    self.proc.stdin.flush()
            except Exception:
                pass
            try:
                self.proc.terminate()
                self.proc.wait(timeout=1.0)
            except Exception:
                try:
                    self.proc.kill()
                except Exception:
                    pass
            self.proc = None

    def _send_locked(self, line: str) -> dict:
        if self.proc is None or self.proc.poll() is not None:
            raise RuntimeError("Simulator process is not running.")
        assert self.proc.stdin is not None and self.proc.stdout is not None
        self.proc.stdin.write(line + "\n")
        self.proc.stdin.flush()
        raw = self.proc.stdout.readline()
        if not raw:
            raise RuntimeError("Simulator process exited unexpectedly.")
        frame = json.loads(raw)
        frame["compileMs"] = self.compile_ms
        frame["buildSeq"] = self.build_seq
        self.last_frame = frame
        return frame

    def compile_and_start(self, reason: str = "startup") -> bool:
        BUILD_DIR.mkdir(parents=True, exist_ok=True)
        cmd = [
            self.cxx,
            "-O0",
            "-std=c++17",
            "-DEPD_SIMULATOR",
            f"-I{INCLUDE_DIR}",
            str(RUNNER_SRC),
            "-o",
            str(BIN_PATH),
        ]
        t0 = time.monotonic()
        res = subprocess.run(cmd, capture_output=True, text=True)
        elapsed_ms = int((time.monotonic() - t0) * 1000)

        with self.lock:
            self.compile_ms = elapsed_ms
            self.build_seq += 1
            if res.returncode != 0:
                self.build_error = (res.stderr or res.stdout or "Compilation failed").strip()
                print(f"[sim] Build failed ({reason}, {elapsed_ms} ms):\n{self.build_error}", file=sys.stderr)
                self.broadcast("build_error", {
                    "error": self.build_error,
                    "compileMs": elapsed_ms,
                    "buildSeq": self.build_seq,
                    "reason": reason,
                })
                return False

            prev = self.last_frame
            self._kill_proc()
            self.proc = subprocess.Popen(
                [str(BIN_PATH)],
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
                bufsize=1,
            )
            self.build_error = None
            if prev is not None:
                restore_cmd = (
                    f"RESTORE {prev['surah']} {prev['playingSurah']} {prev['audioCode']} "
                    f"{1 if prev['wifi'] else 0} {1 if prev['sd'] else 0} {prev['battery']} {prev['screen']} "
                    f"{prev.get('uiModeCode', 0)} {prev.get('focusCode', 2)} {prev.get('jumpCursor', 0)} {prev.get('volume', 2)}"
                )
                frame = self._send_locked(restore_cmd)
            else:
                frame = self._send_locked("STATE")
            print(f"[sim] Built & started ({reason}) in {elapsed_ms} ms")
            self.broadcast("frame", frame)
            return True

    def command(self, line: str) -> dict:
        with self.lock:
            if self.build_error is not None:
                return {"error": self.build_error, "compileMs": self.compile_ms, "buildSeq": self.build_seq}
            frame = self._send_locked(line)
        self.broadcast("frame", frame)
        return frame

    def start_watcher(self):
        def loop():
            prev = self.snapshot_mtimes()
            while not self._stop.is_set():
                time.sleep(0.25)
                cur = self.snapshot_mtimes()
                if cur != prev:
                    changed = [Path(k).name for k, v in cur.items() if prev.get(k) != v]
                    prev = cur
                    # Brief settle window for editors that write atomically
                    time.sleep(0.08)
                    prev = self.snapshot_mtimes()
                    label = ", ".join(changed) if changed else "change"
                    self.compile_and_start(reason=f"changed: {label}")

        t = threading.Thread(target=loop, daemon=True)
        t.start()

    def stop(self):
        self._stop.set()
        with self.lock:
            self._kill_proc()


def load_surahs_meta() -> list[dict]:
    if not SURAHS_JSON.exists():
        return [{"number": i, "name": f"Surah {i}", "englishName": f"Surah {i}", "ayahs": 0} for i in range(1, 115)]
    raw = json.loads(SURAHS_JSON.read_text(encoding="utf-8"))["data"]
    out = []
    for s in raw:
        ar = s["name"].strip()
        for p in ("سُورَةُ ", "سُورَة ", "سورة "):
            if ar.startswith(p):
                ar = ar[len(p):].strip()
                break
        out.append({
            "number": s["number"],
            "arabic": ar,
            "english": s["englishName"],
            "ayahs": s["numberOfAyahs"],
            "meccan": s["revelationType"] == "Meccan",
        })
    return out


def make_handler(sim: SimManager, surahs_bytes: bytes):
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, fmt, *args):
            pass  # Keep terminal output clean

        def _send_json(self, data: dict, status: int = 200):
            body = json.dumps(data).encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            path = urlparse(self.path).path
            if path in ("/", "/index.html"):
                html = INDEX_HTML.read_bytes()
                self.send_response(HTTPStatus.OK)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(html)))
                self.send_header("Cache-Control", "no-store")
                self.end_headers()
                self.wfile.write(html)
            elif path == "/api/surahs":
                self.send_response(HTTPStatus.OK)
                self.send_header("Content-Type", "application/json; charset=utf-8")
                self.send_header("Content-Length", str(len(surahs_bytes)))
                self.end_headers()
                self.wfile.write(surahs_bytes)
            elif path == "/api/state":
                if sim.build_error:
                    self._send_json({"error": sim.build_error, "compileMs": sim.compile_ms, "buildSeq": sim.build_seq})
                elif sim.last_frame:
                    self._send_json(sim.last_frame)
                else:
                    self._send_json({"error": "Not initialized"}, status=503)
            elif path == "/events":
                self.send_response(HTTPStatus.OK)
                self.send_header("Content-Type", "text/event-stream")
                self.send_header("Cache-Control", "no-cache")
                self.send_header("Connection", "keep-alive")
                self.end_headers()
                q = sim.subscribe()
                try:
                    # Send immediate current state on connect
                    if sim.build_error:
                        init = f"event: build_error\ndata: {json.dumps({'error': sim.build_error, 'compileMs': sim.compile_ms, 'buildSeq': sim.build_seq})}\n\n"
                        self.wfile.write(init.encode("utf-8"))
                    elif sim.last_frame:
                        init = f"event: frame\ndata: {json.dumps(sim.last_frame)}\n\n"
                        self.wfile.write(init.encode("utf-8"))
                    self.wfile.flush()
                    while True:
                        try:
                            msg = q.get(timeout=15.0)
                            self.wfile.write(msg)
                            self.wfile.flush()
                        except queue.Empty:
                            self.wfile.write(b": keepalive\n\n")
                            self.wfile.flush()
                except (BrokenPipeError, ConnectionResetError, OSError):
                    pass
                finally:
                    sim.unsubscribe(q)
            else:
                self.send_error(HTTPStatus.NOT_FOUND)

        def do_POST(self):
            path = urlparse(self.path).path
            length = int(self.headers.get("Content-Length", "0"))
            raw = self.rfile.read(length) if length > 0 else b"{}"
            try:
                body = json.loads(raw.decode("utf-8")) if raw else {}
            except Exception:
                self._send_json({"error": "Invalid JSON"}, status=400)
                return

            if path == "/api/action":
                act = str(body.get("action", "")).strip()
                if not act or any(c.isspace() for c in act):
                    self._send_json({"error": "Invalid action"}, status=400)
                    return
                res = sim.command(f"ACTION {act}")
                self._send_json(res)
            elif path == "/api/set":
                key = str(body.get("key", "")).strip()
                val = str(body.get("value", "")).strip()
                if not key or not val or any(c.isspace() for c in key + val):
                    self._send_json({"error": "Invalid key/value"}, status=400)
                    return
                res = sim.command(f"SET {key} {val}")
                self._send_json(res)
            elif path == "/api/rebuild":
                ok = sim.compile_and_start(reason="manual rebuild")
                if ok and sim.last_frame:
                    self._send_json(sim.last_frame)
                else:
                    self._send_json({"error": sim.build_error or "Build failed"}, status=500)
            else:
                self.send_error(HTTPStatus.NOT_FOUND)

    return Handler


def main():
    parser = argparse.ArgumentParser(description="Waveshare 1.54\" E-Paper Local C++ Simulator")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=4154)
    args = parser.parse_args()

    sim = SimManager()
    sim.compile_and_start(reason="startup")
    sim.start_watcher()

    surahs_bytes = json.dumps(load_surahs_meta()).encode("utf-8")
    httpd = ThreadingHTTPServer((args.host, args.port), make_handler(sim, surahs_bytes))
    httpd.daemon_threads = True
    url = f"http://{args.host}:{args.port}"
    print(f"[sim] Waveshare 1.54\" E-Paper Simulator ready at {url}")
    print(f"[sim] Watching {INCLUDE_DIR} and {RUNNER_SRC} for live C++ hot-reload...")
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        print("\n[sim] Shutting down...")
    finally:
        httpd.server_close()
        sim.stop()


if __name__ == "__main__":
    main()
