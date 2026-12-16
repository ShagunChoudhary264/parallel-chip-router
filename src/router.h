#pragma once
#include <cstdint>
#include <iosfwd>
#include <string>
#include <utility>
#include <vector>

struct Cell { int x, y; };                       // one square of the routing grid
struct Net { std::string name; std::vector<Cell> pins; };
struct Problem {
    int w = 0, h = 0;                            // grid size
    int cap_h = 0, cap_v = 0;                    // wires allowed across each horizontal / vertical edge
    std::vector<Net> nets;
};
Problem read_problem(std::istream& in);          // throws std::runtime_error on bad input

struct Options {
    unsigned threads = 1;
    int max_rounds = 60;                         // rip-up and reroute rounds
    size_t batch = 8;                            // connections searched side by side; 1 = fully sequential
};
struct Round { int64_t overflow, wirelength; size_t rerouted; };
struct Connection { int net; Cell a, b; std::vector<int> path; }; // path = grid cells from a to b
struct Result {
    std::vector<Connection> connections;
    std::vector<Round> rounds;                   // rounds[0] is the first pass, before any repair
};

// Splits a net into two-pin connections along a minimum spanning tree.
std::vector<std::pair<int, int>> spanning_tree(const std::vector<Cell>& pins);

// The result depends on `batch`, but never on the number of threads.
Result route(const Problem& p, const Options& opt);
