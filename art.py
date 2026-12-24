#!/usr/bin/env python3
"""Draws the page background into assets/."""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
import skin_art as A
OUT = os.path.join(HERE, "assets"); os.makedirs(OUT, exist_ok=True)
c = A.Canvas(A.PAGE_W, A.PAGE_H)
c.gradient("ff1c2412", "ff080a06"); c.glow(640, 620, 440, "ff4c6010", .5)
for row in (0, 1, 2):
    c.panel(A.row_rect(row), radius=14, fill="66070904", outline="30c3d94e")
c.text("PERRY", A.PAGE_W / 2, 540, 80, "ffc3d94e", "Bold", anchor="mm")
c.text("bass fuzz", A.PAGE_W / 2, 600, 28, "ffa3ad90", anchor="mm")
c.save(os.path.join(OUT, "page.png"))
