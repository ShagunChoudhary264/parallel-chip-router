# Parallel Chip Wire Router

A global router in C++17. It connects the pins of every net on a chip grid without
putting more wires on any edge than the edge can hold.

![before](results/before.png) ![after](results/after.png)

## How it works
1. Each net is split into two-pin connections with a minimum spanning tree (Prim).
2. Every connection gets a shortest path with A* search. Many edges end up overfull.
3. Connections on overfull edges are ripped up and routed again. Overfull edges get more
   expensive each round, so wires move away (the PathFinder idea). This repeats until no edge is overfull.
4. A thread pool searches connections from different parts of the chip at the same time.
   Edge use is read-only during the search, so no locks are needed. Paths are then accepted
   in a fixed order, and clashing ones are searched again. Any number of threads gives the same result.

## Results
Synthetic problem: 512 x 512 grid, 120,000 nets, 257,733 connections, capacity 36.

| | First pass | Final |
|---|---|---|
| Overflow | 29,774 | 0 |
| Wirelength | 8,434,113 | 8,447,701 (+0.16%) |

Median of 3 runs on a 2-core cloud machine: 19.4 s with 1 thread, 14.6 s with 2 threads (1.3x).
`scripts/verify.py` shares no code with the router and confirms that all nets are connected.

## Build and run
```
cmake -S . -B build && cmake --build build
./build/router_tests
python3 scripts/make_problem.py 512 120000 36 1 > problem.txt
./build/router problem.txt -j 2 -o routes.txt
python3 scripts/verify.py problem.txt routes.txt congestion.png   # needs numpy and matplotlib
```

## Limits
- Test problems are generated, not taken from a real chip.
- One horizontal and one vertical layer; vias are not counted.
- Connections of one net do not share wires.
- If a problem has too little capacity, the router stops after 60 rounds with some overflow left.
