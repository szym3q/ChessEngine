#!/usr/bin/env python3
"""Play two builds of the engine against each other on a clock.

    python3 tools/match.py NEW OLD [--base 2] [--inc 0.02] [--seconds 50] [--games-at-once 4] [--seed 0]
                           [--new-threads 1] [--old-threads 1]

Every random 6-ply opening is played twice with colors swapped. NEW's custom
"state" command acts as referee, so run tools/perft_check first if you
changed move generation. Games already running are finished after --seconds.
With more threads play fewer games at once, so they don't fight over the cores.
"""
import argparse, collections, random, subprocess, threading, time

a = argparse.ArgumentParser()
a.add_argument("new"); a.add_argument("old")
a.add_argument("--base", type=float, default=2)
a.add_argument("--inc", type=float, default=0.02)
a.add_argument("--seconds", type=float, default=50)
a.add_argument("--games-at-once", type=int, default=4)
a.add_argument("--seed", type=int, default=0)
a.add_argument("--new-threads", type=int, default=1)
a.add_argument("--old-threads", type=int, default=1)
a = a.parse_args()
end = time.time() + a.seconds
result, lock, lowest, errors = collections.Counter(), threading.Lock(), [a.base], []


class Engine:
    def __init__(self, path, threads=1):
        self.path = path
        self.p = subprocess.Popen([path], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
        if threads > 1:
            self.send(f"setoption name Threads value {threads}")

    def send(self, text):
        self.p.stdin.write(text + "\n")

    def ask(self, text, until):
        self.send(text)
        while True:
            line = self.p.stdout.readline()
            if not line:
                raise RuntimeError(f"{self.path} stopped after: {text}")
            if line.startswith(until):
                return line.split()


def state(referee, moves):
    return referee.ask("position startpos moves " + " ".join(moves) + "\nstate", "state ")


def play(new, old, referee, opening, new_side):
    """Returns the winning side (0 white, 1 black) or None for a draw."""
    moves, clock = opening[:], [a.base, a.base]
    for e in (new, old):
        e.send("ucinewgame")
    while True:
        s = state(referee, moves)
        if s[4] in ("1", "2"):
            return int(s[4]) - 1
        if s[4] == "3" or int(s[5]) > 2 or int(s[6]) > 99 or len(moves) > 300:
            return None
        side = len(moves) % 2
        go = "go wtime %d btime %d winc %d binc %d" % (clock[0] * 1e3, clock[1] * 1e3, a.inc * 1e3, a.inc * 1e3)
        start = time.time()
        move = (new if side == new_side else old).ask("position startpos moves " + " ".join(moves) + "\n" + go, "bestmove")[1]
        clock[side] -= time.time() - start
        if side == new_side:
            lowest[0] = min(lowest[0], clock[side])
        if clock[side] < 0:
            with lock:
                result["new lost on time" if side == new_side else "old lost on time"] += 1
            return 1 - side
        clock[side] += a.inc
        moves.append(move)


def worker(seed):
    rng, engines = random.Random(seed), [Engine(a.new, a.new_threads), Engine(a.old, a.old_threads), Engine(a.new)]
    try:
        while time.time() < end:
            opening = []
            while len(opening) < 6:
                s = state(engines[2], opening)
                if s[4] != "0":
                    opening = []
                else:
                    opening.append(rng.choice(s[7:]))
            for new_side in (0, 1):
                winner = play(*engines, opening, new_side)
                with lock:
                    result["draws" if winner is None else "wins" if winner == new_side else "losses"] += 1
    except Exception as e:
        errors.append(e)
    finally:
        for e in engines:
            e.p.kill()


threads = [threading.Thread(target=worker, args=(a.seed * 1000 + i,)) for i in range(a.games_at_once)]
for t in threads: t.start()
for t in threads: t.join()
w, d, l = result["wins"], result["draws"], result["losses"]
print(f"NEW: {w} wins, {d} draws, {l} losses" + (f"  ({(w + d / 2) / (w + d + l):.0%} score)" if w + d + l else ""))
print(f"lost on time: new {result['new lost on time']}, old {result['old lost on time']}; NEW's lowest clock {lowest[0]:.2f} s")
if errors:
    raise SystemExit(f"FAILED: {errors[0]}")
