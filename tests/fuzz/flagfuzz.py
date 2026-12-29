#!/usr/bin/env python3
"""drcfuzz.py with cases made mostly of instructions that set or read flags
(ALU, INC/DEC, shifts, SETcc, Jcc) and MOV. Same arguments as drcfuzz.py."""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drcfuzz

KINDS = [0, 1, 2, 3, 4, 6, 6, 7, 11, 11, 12, 12, 18, 18, 19, 28, 28, 27]    # Case.step's k
any_step = drcfuzz.Case.step


def step(self):
    r = self.r
    if r.random() < 0.12:
        return any_step(self)
    real = r.randrange
    first = [True]

    def randrange(*a):
        if first[0]:
            first[0] = False
            return r.choice(KINDS)
        return real(*a)
    r.randrange = randrange
    try:
        return any_step(self)
    finally:
        r.randrange = real


drcfuzz.Case.step = step

if __name__ == "__main__":
    sys.exit(drcfuzz.main(sys.argv))
