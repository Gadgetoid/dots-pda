import sys

sys.path.insert(0, sys.argv[1])
import rng
from grid import Board

board = Board(6, 6, 2, 5, rng.mulberry32(int(sys.argv[2]) if len(sys.argv) > 2 else 0))
board.fill()
print("".join(str(board.at(col, row).colour + 1) for row in range(6) for col in range(6)))
