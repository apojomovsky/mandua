"""Finds a button by its colour in a picture of the screen.

Usage: find_colour.py <picture> <colour as RRGGBB>
Prints the middle of the largest filled area, as "<x> <y>"; fails if there is
none as large as a button.
"""

import subprocess
import sys


def main():
    picture, colour = sys.argv[1:]
    wanted = bytes.fromhex(colour)
    size = subprocess.check_output(["identify", "-format", "%w %h", picture])
    width, height = map(int, size.split())
    data = subprocess.check_output(["convert", picture, "-depth", "8", "rgb:-"])
    rows = []
    for y in range(height):
        row = data[y * width * 3 : (y + 1) * width * 3]
        # Text on a button interrupts its lines, but not the ones at its top.
        at = row.find(wanted * 60)
        while at >= 0 and at % 3:
            at = row.find(wanted * 60, at + 1)
        if at >= 0:
            end = at
            while row[end : end + 3] == wanted:
                end += 3
            rows.append((y, at // 3, end // 3))
    # An outline has lines too, but not one after another.
    rows = [row for row in rows if any(abs(row[0] - other[0]) == 1 for other in rows)]
    if len(rows) < 6 or rows[-1][0] - rows[0][0] < 15:
        return 1
    print((rows[0][1] + rows[0][2]) // 2, (rows[0][0] + rows[-1][0]) // 2)
    return 0


sys.exit(main())
