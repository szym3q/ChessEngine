#!/usr/bin/env python3
"""Web server that lets people on the same Wi-Fi play against the chess engine.

    python3 web/server.py [--port 8000]

Uses only the Python standard library. The engine (build/ChessEngine) does the
rules and the thinking; the browser sends the full move list on every request,
so the server keeps no game state and many people can play at once.
"""
import argparse
import json
import math
import os
import queue
import random
import re
import select
import socket
import subprocess
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ENGINE = ROOT / "build" / "ChessEngine"
MOVE_RE = re.compile(r"[a-h][1-8][a-h][1-8][qrbn]?")
MAX_MOVES = 900  # just a sanity limit on requests

SHOWN_LINES = 3  # best lines sent to the browser
ALL_MOVES = 256  # more than any position has
# "spread" is how many centipawns worse a move can be and still be tempting.
LEVELS = {
    "beginner": {"go": "go depth 1 movetime 1000", "spread": 400},
    "easy": {"go": "go depth 1 movetime 1000", "spread": 130},
    "medium": {"go": "go depth 3 movetime 1000", "spread": 35},
    "advanced": {"go": "go depth 5 movetime 1000", "spread": 15},
    "hard": {"go": "go depth 7 movetime 1000", "spread": 0},
    "max": {"go": "go movetime 2500", "spread": 0},
}


# Full power uses most of the processor, shared by the games that are thinking at that moment.
MAX_THREADS = max(1, (os.cpu_count() or 1) * 2 // 3)
full_power_games = 0
full_power_lock = threading.Lock()

HASH_MB = 128  # memory each thinking engine uses to remember positions

MAX_CLOCK_MS = 3 * 60 * 60 * 1000
MAX_INCREMENT_MS = 60 * 1000


class EngineError(Exception):
    pass


class ClientGone(Exception):
    """The browser left (new game, closed page), so nobody needs the answer."""


class Engine:
    """One engine process, spoken to over UCI."""

    def __init__(self):
        self.proc = None

    def ask(self, commands, until, timeout=15, client=None):
        if self.proc is None or self.proc.poll() is not None:
            self.proc = subprocess.Popen(
                [str(ENGINE)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0
            )
            self.buffer = b""
        try:
            self.proc.stdin.write(("\n".join(commands) + "\n").encode())
            lines, deadline = [], time.monotonic() + timeout
            while True:
                while b"\n" in self.buffer:
                    raw, self.buffer = self.buffer.split(b"\n", 1)
                    lines.append(raw.decode())
                    if lines[-1].startswith(until):
                        return lines
                left = deadline - time.monotonic()
                watched = [self.proc.stdout] + ([client] if client else [])
                ready = select.select(watched, [], [], left)[0] if left > 0 else []
                if not ready:
                    raise EngineError("engine timed out")
                if client in ready and not client.recv(1, socket.MSG_PEEK):
                    raise ClientGone
                if self.proc.stdout not in ready:
                    client = None  # the client sent something extra: stop watching it
                    continue
                chunk = self.proc.stdout.read(65536)
                if not chunk:
                    raise EngineError("engine stopped")
                self.buffer += chunk
        except (EngineError, ClientGone, OSError) as error:
            self.close()  # a fresh process is started on the next request
            if isinstance(error, (ClientGone, ConnectionError)):
                raise ClientGone
            raise EngineError(str(error))

    def close(self):
        if self.proc:
            self.proc.kill()
            self.proc.wait()
            self.proc = None


def read_clock(data):
    """The computer's remaining time and increment in ms, or None without a clock."""
    clock = data.get("clock")
    if clock is None:
        return None
    left, inc = clock["left"], clock["inc"]
    if type(left) is not int or type(inc) is not int:
        raise ValueError
    if not (0 < left <= MAX_CLOCK_MS and 0 <= inc <= MAX_INCREMENT_MS):
        raise ValueError
    return left, inc


def position(moves):
    return "position startpos" + (" moves " + " ".join(moves) if moves else "")


def insufficient_material(board):
    pieces = [p for p in board.lower() if p not in ".k"]
    return not pieces or pieces in (["n"], ["b"])


def read_state(engine, moves):
    line = engine.ask([position(moves), "state"], "state ")[-1]
    _, board, turn, check, result, reps, clock, *legal = line.split()
    over = {"0": None, "1": "white", "2": "black", "3": "stalemate"}[result]
    if over is None:
        if int(reps) >= 3:
            over = "repetition"
        elif int(clock) >= 100:
            over = "fifty"
        elif insufficient_material(board):
            over = "material"
    return {
        "moves": moves,
        "board": board,
        "turn": turn,
        "check": check == "1",
        "over": over,
        "legal": [] if over else legal,
    }


def choose(ranked, spread):
    """Pick the best move, or on easier levels sometimes a slightly worse one."""
    if not spread:
        return ranked[0]
    best = ranked[0][1]
    weights = [math.exp((score - best) / spread) for _, score in ranked]
    return random.choices(ranked, weights)[0]


def bot_move(engine, moves, level, clock, client):
    global full_power_games
    if level != "max":
        return search(engine, moves, level, clock, client, threads=1)
    with full_power_lock:
        full_power_games += 1
        threads = max(1, MAX_THREADS // full_power_games)
    try:
        return search(engine, moves, level, clock, client, threads)
    finally:
        with full_power_lock:
            full_power_games -= 1


def search(engine, moves, level, clock, client, threads):
    settings = LEVELS[level]
    go, timeout = settings["go"], 15
    if clock and level == "max":
        left, inc = clock
        go = f"go wtime {left} btime {left} winc {inc} binc {inc}"
        timeout += left / 1000
    # Easier levels pick from all moves, so every score has to be exact. That's slower,
    # so the others only ask for the lines shown.
    exact = ALL_MOVES if settings["spread"] else SHOWN_LINES
    commands = [
        f"setoption name MultiPV value {exact}",
        f"setoption name Threads value {threads}",
        f"setoption name Hash value {HASH_MB}",
        position(moves),
        go,
    ]
    lines = engine.ask(commands, "bestmove", timeout, client)
    ranked, best_lines, info = [], [], {}
    for line in lines:
        if line.startswith("info string ranked"):
            ranked = [(m, int(s)) for m, s in (x.split(":") for x in line.split()[3:])]
        elif line.startswith("info string line"):
            _, _, _, line_score, first, *steps = line.split()
            best_lines.append({"score": int(line_score), "move": first, "steps": steps})
        elif line.startswith("info depth"):
            words = line.split()
            info["depth"] = int(words[2])
        elif line.startswith("info time"):  # totals, printed once at the end
            words = line.split()
            info.update(time=int(words[2]), nodes=int(words[4]))
    if not ranked:
        raise EngineError("engine found no move")
    move, score = choose(ranked, settings["spread"])
    return move, {**info, "score": score, "lines": best_lines[:SHOWN_LINES]}


class Handler(BaseHTTPRequestHandler):
    engines: "queue.Queue[Engine]"  # for thinking, which can take a while
    referees: "queue.Queue[Engine]"  # for quick rule checks, so those never wait

    def reply(self, status, body, content_type="application/json"):
        if not isinstance(body, bytes):
            body = json.dumps(body).encode()
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-cache")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        path = self.path.split("?")[0]
        if path == "/":
            page = (ROOT / "web" / "index.html").read_bytes()
            return self.reply(200, page, "text/html; charset=utf-8")
        piece = re.fullmatch(r"/assets/([wb][KQRBNP]\.png)", path)
        if piece:
            return self.reply(200, (ROOT / "assets" / piece[1]).read_bytes(), "image/png")
        self.reply(404, {"error": "not found"})

    def do_POST(self):
        if self.path not in ("/api/state", "/api/bot"):
            return self.reply(404, {"error": "not found"})
        try:
            size = int(self.headers.get("Content-Length", 0))
            if not 0 < size <= 20000:
                raise ValueError
            data = json.loads(self.rfile.read(size))
            moves, level, clock = data["moves"], data.get("level", "easy"), read_clock(data)
            # Checked strictly because these strings are written to the engine's input.
            if (
                not isinstance(moves, list)
                or len(moves) > MAX_MOVES
                or not all(isinstance(m, str) and MOVE_RE.fullmatch(m) for m in moves)
                or level not in LEVELS
            ):
                raise ValueError
        except (ValueError, KeyError, TypeError):
            return self.reply(400, {"error": "bad request"})

        pool = self.engines if self.path == "/api/bot" else self.referees
        engine = pool.get()
        try:
            state = read_state(engine, moves)
            if self.path == "/api/bot" and not state["over"]:
                move, thinking = bot_move(engine, moves, level, clock, self.connection)
                state = {**read_state(engine, moves + [move]), "thinking": thinking}
        except ClientGone:
            return
        except EngineError as error:
            return self.reply(500, {"error": str(error)})
        finally:
            pool.put(engine)
        self.reply(200, state)

    def log_message(self, *args):
        pass


def lan_address():
    """This computer's address on the local network (no data is sent)."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        try:
            s.connect(("192.168.255.255", 1))
            return s.getsockname()[0]
        except OSError:
            return "127.0.0.1"


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--port", type=int, default=8000)
    parser.add_argument("--engines", type=int, default=5, help="games that can think at once")
    args = parser.parse_args()
    if not ENGINE.exists():
        raise SystemExit("Build the engine first: cmake -B build && cmake --build build --target ChessEngine")

    Handler.engines = queue.Queue()
    Handler.referees = queue.Queue()
    engines = [Engine() for _ in range(args.engines + 2)]
    for i, engine in enumerate(engines):
        (Handler.referees if i < 2 else Handler.engines).put(engine)
    server = ThreadingHTTPServer(("0.0.0.0", args.port), Handler)
    server.daemon_threads = True
    print(f"On this computer:  http://localhost:{args.port}")
    print(f"On phones (same Wi-Fi):  http://{lan_address()}:{args.port}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        for engine in engines:
            engine.close()


if __name__ == "__main__":
    main()
