#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""
Writes assets/demo/welcome.tap: our own Spectrum BASIC program. It greets the player and is a
keyboard tester for the USB keyboard plugged into the PS5. Standard library only.
"""
import os
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

TOKENS = {"INKEY$": 0xA6, "CODE": 0xAF, "LEN": 0xB1, "AND": 0xC6, "<=": 0xC7, ">=": 0xC8, "<>": 0xC9,
          "THEN": 0xCB, "TO": 0xCC, "STEP": 0xCD, "BEEP": 0xD7, "INK": 0xD9, "PAPER": 0xDA, "BRIGHT": 0xDC,
          "READ": 0xE3, "DATA": 0xE4, "BORDER": 0xE7, "FOR": 0xEB, "GOTO": 0xEC, "LET": 0xF1, "NEXT": 0xF3,
          "PRINT": 0xF5, "CLS": 0xFB, "IF": 0xFA, "AT": 0xAC}

# keywords in capitals, variables in small letters
PROGRAM = """
10 BORDER 0: PAPER 0: INK 7: BRIGHT 1: CLS
20 FOR r=1 TO 5: READ a$: FOR c=1 TO LEN a$
30 LET p=7: IF c>20 THEN LET p=6
40 IF a$(c TO c)="#" THEN PRINT AT r,c-1; PAPER p;" "
50 NEXT c: NEXT r
60 PRINT AT 7,3;"The Speccy is back, on PS5"
70 PRINT AT 9,7; INK 5;"Made by Superfurry"
80 PRINT AT 11,0; PAPER 2;"        "; PAPER 6;"        "; PAPER 4;"        "; PAPER 5;"        "
90 PRINT AT 13,1; INK 6;"KEYBOARD CHECK"
100 PRINT AT 14,1;"Plug one in and start typing"
110 PRINT AT 21,3; INK 5;"OPTIONS or ESC: your games"
120 FOR n=0 TO 12 STEP 4: BEEP 1/12,n: NEXT n: BEEP 1/5,19
130 LET t$=""
140 LET s$=t$+"_                              "
150 PRINT AT 16,1; PAPER 1;s$( TO 30)
160 LET k$=INKEY$: IF k$="" THEN GOTO 160
170 LET c=CODE k$: LET n$=""
180 IF c=13 THEN LET t$="": LET n$="ENTER"
190 IF c=12 THEN LET n$="BACKSPACE"
200 IF c=12 AND LEN t$>0 THEN LET t$=t$( TO LEN t$-1)
210 IF c>=32 AND c<=126 THEN LET t$=t$+k$: LET n$=k$
220 IF c=32 THEN LET n$="SPACE"
230 IF c=96 THEN LET n$="POUND"
240 IF LEN t$>29 THEN LET t$=t$(2 TO )
250 PRINT AT 18,1;"Key: "; INK 6;n$;"              "
260 PRINT AT 19,1;"Spectrum code: ";c;"   "
270 BEEP 1/50,24
280 IF INKEY$=k$ THEN GOTO 280
290 GOTO 140
900 DATA "### # # ##  ##  # # ### ### # #"
910 DATA "#   # # # # # # # # #     # # #"
920 DATA "##  # # ##  ##   #  ##   #   #"
930 DATA "#   # # # # # #  #    # #   # #"
940 DATA "#   ### # # # #  #  ##  ### # #"
"""


def encode(source):
    """One line of BASIC to the bytes the Spectrum stores."""
    out = bytearray()
    names = sorted(TOKENS, key=len, reverse=True)
    in_string = False
    i = 0
    while i < len(source):
        c = source[i]
        if c == '"':
            in_string = not in_string
        if not in_string:
            word = next((n for n in names if source.startswith(n, i)), None)
            if word:
                while out and out[-1] == 32:  # the machine prints its own spaces round a keyword
                    out.pop()
                out.append(TOKENS[word])
                i += len(word)
                while i < len(source) and source[i] == " ":
                    i += 1
                continue
            if c.isdigit():
                j = i
                while j < len(source) and source[j].isdigit():
                    j += 1
                value = int(source[i:j])
                # the digits, then the hidden five-byte form of a small whole number
                out += source[i:j].encode() + bytes([0x0E, 0, 0]) + struct.pack("<H", value) + b"\0"
                i = j
                continue
        out.append(ord(c))
        i += 1
    return bytes(out)


def block(flag, data):
    body = bytes([flag]) + data
    check = 0
    for b in body:
        check ^= b
    return struct.pack("<H", len(body) + 1) + body + bytes([check])


def main():
    prog = bytearray()
    for line in PROGRAM.strip().split("\n"):
        number, source = line.split(" ", 1)
        body = encode(source) + b"\r"
        prog += struct.pack(">H", int(number)) + struct.pack("<H", len(body)) + body
    header = bytes([0]) + b"Furry5ZX  " + struct.pack("<HHH", len(prog), 10, len(prog))
    out = os.path.join(ROOT, "assets", "demo", "welcome.tap")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "wb") as f:
        f.write(block(0x00, header) + block(0xFF, bytes(prog)))
    print(out, len(prog), "bytes of BASIC")


if __name__ == "__main__":
    main()
