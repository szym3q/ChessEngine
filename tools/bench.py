#!/usr/bin/env python3
"""Fixed-depth search on three positions: best move, score, nodes and time.

    python3 tools/bench.py build/ChessEngine

A pure speed-up must keep move, score and nodes identical.
"""
import subprocess, sys

POSITIONS = [
    ("opening", 8, "r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 0 1"),
    ("tactical", 6, "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"),
    ("endgame", 10, "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1"),
]
for name, depth, fen in POSITIONS:
    text = f"ucinewgame\nposition fen {fen}\ngo depth {depth}\nquit\n"
    out = subprocess.run([sys.argv[1]], input=text, capture_output=True, text=True, check=True).stdout.splitlines()
    info = [l.split() for l in out if l.startswith(f"info depth {depth} ")][-1]
    best = [l for l in out if l.startswith("bestmove")][-1].split()[1]
    print(f"{name:9} depth {depth:2}  {best:6} {info[5]:>5} cp  {int(info[9]):>12,} nodes  {info[7]:>6} ms")
