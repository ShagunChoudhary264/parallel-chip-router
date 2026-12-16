#include <algorithm>
#include <cstdio>
#include <random>
#include <sstream>
#include <stdexcept>
#include "../src/router.h"
#include "../src/thread_pool.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d  %s\n", __LINE__, #c); ++failures; } } while (0)

static Problem random_problem(int seed, int w, int h, int cap, int nets) {
    std::mt19937 rng(seed);
    Problem p{w, h, cap, cap, {}};
    for (int i = 0; i < nets; ++i) {
        Net n{"n" + std::to_string(i), {}};
        for (int k = 2 + int(rng() % 3); k > 0; --k) n.pins.push_back({int(rng() % w), int(rng() % h)});
        p.nets.push_back(n);
    }
    return p;
}
static bool valid(const Problem& p, const Result& r) { // every path is joined up and ends on its pins
    for (const Connection& c : r.connections) {
        if (c.path.empty() || c.path.front() != c.a.y * p.w + c.a.x || c.path.back() != c.b.y * p.w + c.b.x) return false;
        for (size_t i = 1; i < c.path.size(); ++i) {
            const int a = c.path[i - 1], b = c.path[i];
            if (std::abs(a % p.w - b % p.w) + std::abs(a / p.w - b / p.w) != 1) return false;
        }
    }
    return true;
}

static void test_shortest_when_empty() {
    const Problem p{30, 20, 5, 5, {{"a", {{2, 3}, {25, 17}}}}};
    const Result r = route(p, {});
    CHECK(valid(p, r) && r.rounds.size() == 1 && r.rounds[0].overflow == 0 && r.rounds[0].wirelength == 23 + 14);
}
static void test_detour() { // three identical wires, room for one per edge: two must go around
    const Cell a{1, 5}, b{8, 5};
    const Problem p{10, 11, 1, 1, {{"a", {a, b}}, {"b", {a, b}}, {"c", {a, b}}}};
    const Result r = route(p, {});
    CHECK(valid(p, r) && r.rounds[0].overflow > 0 && r.rounds.back().overflow == 0);
    CHECK(r.rounds.back().wirelength >= 25 && r.rounds.back().wirelength <= 29); // 25 is the best possible; this is a heuristic
}
static void test_impossible_stops() {
    const Problem p{5, 1, 1, 1, {{"a", {{0, 0}, {4, 0}}}, {"b", {{0, 0}, {4, 0}}}}};
    Options o; o.max_rounds = 5;
    const Result r = route(p, o);
    CHECK(r.rounds.size() == 6 && r.rounds.back().overflow == 4);
}
static void test_narrow_grid() {
    const Problem p{1, 6, 1, 1, {{"a", {{0, 0}, {0, 5}}}}};
    const Result r = route(p, {});
    CHECK(valid(p, r) && r.rounds[0].overflow == 0 && r.rounds[0].wirelength == 5);
}
static void test_threads_give_same_answer() {
    for (int seed = 0; seed < 15; ++seed) {
        const Problem p = random_problem(seed, 40, 30, 4, 250);
        Options one, four;
        one.threads = 1; four.threads = 4;
        one.max_rounds = four.max_rounds = 15;
        const Result a = route(p, one), b = route(p, four);
        CHECK(valid(p, a) && a.connections.size() == b.connections.size());
        bool same = true;
        for (size_t i = 0; i < a.connections.size(); ++i) same &= a.connections[i].path == b.connections[i].path;
        CHECK(same);
    }
}
static void test_tree_and_input() {
    CHECK(spanning_tree({{0, 0}, {10, 0}, {1, 0}, {11, 0}}).size() == 3);
    CHECK(spanning_tree({{4, 4}}).empty());
    std::istringstream good("grid 4 4\ncapacity 1 1\nnets 1\nx 2 0 0 3 3\n"), bad("grid 4 4\ncapacity 1 1\nnets 1\nx 2 0 0 9 3\n");
    CHECK(read_problem(good).nets.size() == 1);
    bool threw = false;
    try { read_problem(bad); } catch (const std::runtime_error&) { threw = true; }
    CHECK(threw);
}
static void test_pool_error() {
    ThreadPool pool(3);
    bool threw = false;
    try { pool.parallel_for(50, [](size_t i, unsigned) { if (i == 20) throw std::runtime_error("x"); }); }
    catch (const std::runtime_error&) { threw = true; }
    CHECK(threw);
}
int main() {
    test_shortest_when_empty(); test_detour(); test_impossible_stops(); test_narrow_grid();
    test_threads_give_same_answer(); test_tree_and_input(); test_pool_error();
    std::printf(failures ? "%d checks failed\n" : "all tests passed\n", failures);
    return failures ? 1 : 0;
}
