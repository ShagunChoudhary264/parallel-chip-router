"""Create a synthetic routing problem with crowded areas.
usage: make_problem.py <grid size> <nets> <capacity> <seed> > problem.txt"""
import random, sys

size, nets, cap, seed = map(int, sys.argv[1:5])
rnd = random.Random(seed)
hot = [(rnd.uniform(0.2, 0.8) * size, rnd.uniform(0.2, 0.8) * size) for _ in range(6)]  # busy spots, like macros


def near(x, y, reach):
    """Random cell around (x, y). Draws again instead of piling pins up on the border."""
    while True:
        a, b = round(rnd.gauss(x, reach)), round(rnd.gauss(y, reach))
        if 0 <= a < size and 0 <= b < size:
            return a, b


print(f"grid {size} {size}\ncapacity {cap} {cap}\nnets {nets}")
for i in range(nets):
    if rnd.random() < 0.3:
        cx, cy = rnd.choice(hot)
        x, y = near(cx, cy, size * 0.08)
    else:
        x, y = rnd.uniform(0, size - 1), rnd.uniform(0, size - 1)
    reach = size * (0.02 if rnd.random() < 0.8 else 0.12)  # most wires are short
    pins = [near(x, y, reach) for _ in range(rnd.choice([2, 2, 2, 3, 3, 4, 6]))]
    print(f"n{i}", len(pins), *(v for p in pins for v in p))
