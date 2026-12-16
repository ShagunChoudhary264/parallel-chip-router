"""Independent check of a routing result. Shares no code with the router.
usage: verify.py <problem.txt> <routes.txt> [congestion.png]"""
import itertools, sys
import numpy as np

lines = open(sys.argv[1]).read().split("\n")
w, h = map(int, lines[0].split()[1:])
cap = dict(zip("hv", map(int, lines[1].split()[1:])))
pins = {}
for l in lines[3:]:
    f = l.split()
    if f:
        v = list(map(int, f[2:]))
        pins[f[0]] = set(zip(v[::2], v[1::2]))

use = {"h": np.zeros((h, w), int), "v": np.zeros((h, w), int)}
done = set()
for name, group in itertools.groupby(open(sys.argv[2]), key=lambda l: l.split(" ", 1)[0].strip()):
    assert name in pins and name not in done, f"{name}: unknown or repeated net"
    done.add(name)
    parts = []  # joined-up groups of cells in this net
    for line in group:
        cells = np.array(line.split()[1:], int).reshape(-1, 2)
        assert (cells >= 0).all() and (cells < (w, h)).all(), f"{name}: leaves the grid"
        a, b = cells[:-1], cells[1:]
        assert (np.abs(a - b).sum(1) == 1).all(), f"{name}: broken path"
        low = np.minimum(a, b)
        flat = a[:, 1] == b[:, 1]
        np.add.at(use["h"], (low[flat, 1], low[flat, 0]), 1)
        np.add.at(use["v"], (low[~flat, 1], low[~flat, 0]), 1)
        mine = set(map(tuple, cells.tolist()))
        touching = [p for p in parts if p & mine]
        parts = [p for p in parts if not p & mine] + [mine.union(*touching)]
    assert any(pins[name] <= p for p in parts), f"{name}: pins are not connected"
assert all(n in done or len(v) < 2 for n, v in pins.items()), "some nets were not routed"
over = sum(int(np.maximum(0, use[d] - cap[d]).sum()) for d in "hv")
print(f"{len(pins)} nets connected, wirelength {use['h'].sum() + use['v'].sum()}, overflow {over}")
if len(sys.argv) > 3:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    grid = np.maximum(use["h"] / cap["h"], use["v"] / cap["v"]) * 100
    plt.figure(figsize=(6, 5))
    plt.imshow(grid, origin="lower", cmap="inferno", vmin=0, vmax=200)
    plt.colorbar(label="Edge use (% of capacity)")
    plt.title(f"Overflow: {over}")
    plt.tight_layout()
    plt.savefig(sys.argv[3], dpi=110)
