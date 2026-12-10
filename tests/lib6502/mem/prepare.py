#!/usr/bin/env python3
"""Place libmem's relocatable workspaces at fixed test addresses.

Only storage directives are changed: the instructions under test come directly
from libmem.a65. Fail rather than silently testing a stale transformation.
"""
import pathlib
import sys

source = pathlib.Path(sys.argv[1]).read_text()
zero = "\t.zero\np1\t.word 0\np2\t.word 0\np3\t.word 0\np4\t.word 0\np5\t.word 0\n\t.text"
data = "\t.data\t;.bss\ntaddr\t.word 0\nfl\t.byt 0\npid\t.byt 0\n\t.text"
if source.count(zero) != 1 or source.count(data) != 1:
    sys.exit("libmem workspace layout changed; update the test fixture")
source = source.replace(zero, "p1=$80\np2=$82\np3=$84\np4=$86\np5=$88")
source = source.replace(data, "taddr=$8a\nfl=$8c\npid=$8d")
pathlib.Path(sys.argv[2]).write_text(source)
