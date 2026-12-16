#include "router.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <istream>
#include <stdexcept>
#include "thread_pool.h"

Problem read_problem(std::istream& in) {
    const auto fail = [](const std::string& why) { throw std::runtime_error("bad input: " + why); };
    Problem p;
    std::string word;
    size_t nets = 0;
    if (!(in >> word >> p.w >> p.h) || word != "grid" || p.w < 1 || p.h < 1 || p.w > 20000 || p.h > 20000)
        fail("expected 'grid <width> <height>'");
    if (!(in >> word >> p.cap_h >> p.cap_v) || word != "capacity" || p.cap_h < 0 || p.cap_v < 0)
        fail("expected 'capacity <horizontal> <vertical>'");
    if (!(in >> word >> nets) || word != "nets") fail("expected 'nets <count>'");
    for (size_t i = 0; i < nets; ++i) {
        Net n;
        size_t pins = 0;
        if (!(in >> n.name >> pins)) fail("net " + std::to_string(i) + " is incomplete");
        for (size_t k = 0; k < pins; ++k) {
            Cell c{};
            if (!(in >> c.x >> c.y) || c.x < 0 || c.y < 0 || c.x >= p.w || c.y >= p.h) fail("pin outside the grid in " + n.name);
            n.pins.push_back(c);
        }
        p.nets.push_back(std::move(n));
    }
    return p;
}

static int distance(Cell a, Cell b) { return std::abs(a.x - b.x) + std::abs(a.y - b.y); }

std::vector<std::pair<int, int>> spanning_tree(const std::vector<Cell>& pins) { // Prim's algorithm
    const int n = int(pins.size());
    std::vector<std::pair<int, int>> tree;
    std::vector<int> best(n, INT_MAX), from(n, 0);
    std::vector<char> in_tree(n, 0);
    for (int step = 0, u = 0; step + 1 < n; ++step) {
        in_tree[u] = 1;
        for (int v = 0; v < n; ++v)
            if (!in_tree[v] && distance(pins[u], pins[v]) < best[v]) { best[v] = distance(pins[u], pins[v]); from[v] = u; }
        int next = -1;
        for (int v = 0; v < n; ++v)
            if (!in_tree[v] && (next < 0 || best[v] < best[next])) next = v;
        tree.push_back({from[next], next});
        u = next;
    }
    return tree;
}

namespace {
// Edge 2*cell goes right from a cell and edge 2*cell+1 goes up.
struct Grid {
    const Problem& p;
    struct Edge { int used = 0; float history = 0; }; // history grows every round an edge stays overfull
    std::vector<Edge> edges;
    float pressure = 0;         // price of one extra wire on a full edge
    explicit Grid(const Problem& q) : p(q), edges(size_t(q.w) * q.h * 2) {}

    int cap(int e) const { return e & 1 ? p.cap_v : p.cap_h; }
    int edge(int a, int b) const { const int lo = std::min(a, b); return std::abs(a - b) == 1 && p.w > 1 ? 2 * lo : 2 * lo + 1; }
    float cost(int e) const { // never below 1, which keeps the A* estimate valid
        const int extra = edges[e].used + 1 - cap(e);
        return (1 + edges[e].history) * (extra > 0 ? 1 + pressure * float(extra) : 1.0f);
    }
    void apply(const std::vector<int>& path, int d) {
        for (size_t i = 1; i < path.size(); ++i) edges[edge(path[i - 1], path[i])].used += d;
    }
    bool overfull(const std::vector<int>& path) const {
        for (size_t i = 1; i < path.size(); ++i) {
            const int e = edge(path[i - 1], path[i]);
            if (edges[e].used > cap(e)) return true;
        }
        return false;
    }
};

// A* search. Each thread owns one, so searches share nothing that is written to.
// The alignment keeps two threads' searchers off the same cache line. Without it the
// cores keep stealing that line from each other and two threads are no faster than one.
class alignas(128) Searcher {
public:
    explicit Searcher(const Problem& p) : w_(p.w), h_(p.h), seen_(size_t(p.w) * p.h) {}

    // Cheapest path between a and b inside their bounding box grown by `margin`.
    std::vector<int> run(const Grid& g, Cell a, Cell b, int margin) {
        const int x1 = std::max(0, std::min(a.x, b.x) - margin), x2 = std::min(w_ - 1, std::max(a.x, b.x) + margin);
        const int y1 = std::max(0, std::min(a.y, b.y) - margin), y2 = std::min(h_ - 1, std::max(a.y, b.y) + margin);
        const int src = a.y * w_ + a.x, dst = b.y * w_ + b.x;
        if (++now_ == 0) { std::fill(seen_.begin(), seen_.end(), Seen{}); now_ = 1; }
        heap_.clear();
        const auto visit = [&](int c, int x, int y, float d, int from) {
            Seen& s = seen_[c];
            if (s.stamp == now_ && s.dist <= d) return;
            s = {now_, d, from};
            heap_.push_back({d + float(distance({x, y}, b)), d, c});
            std::push_heap(heap_.begin(), heap_.end());
        };
        visit(src, a.x, a.y, 0, -1);
        while (!heap_.empty()) {
            std::pop_heap(heap_.begin(), heap_.end());
            const Node n = heap_.back();
            heap_.pop_back();
            if (n.dist > seen_[n.cell].dist) continue; // a cheaper way here was found later
            if (n.cell == dst) break;
            const int x = n.cell % w_, y = n.cell / w_, c = n.cell;
            if (x < x2) visit(c + 1, x + 1, y, n.dist + g.cost(2 * c), c);
            if (x > x1) visit(c - 1, x - 1, y, n.dist + g.cost(2 * (c - 1)), c);
            if (y < y2) visit(c + w_, x, y + 1, n.dist + g.cost(2 * c + 1), c);
            if (y > y1) visit(c - w_, x, y - 1, n.dist + g.cost(2 * (c - w_) + 1), c);
        }
        std::vector<int> path;
        for (int c = dst; c != -1; c = seen_[c].from) path.push_back(c);
        std::reverse(path.begin(), path.end());
        return path;
    }

private:
    struct Node {
        float total, dist; int cell;
        bool operator<(const Node& o) const { // std heaps put the largest first
            if (total != o.total) return total > o.total;
            if (dist != o.dist) return dist < o.dist; // on a tie, prefer the one closer to the target
            return cell > o.cell;
        }
    };
    int w_, h_;
    struct Seen { uint32_t stamp = 0; float dist = 0; int from = -1; }; // valid only if stamp == now_
    std::vector<Seen> seen_; // kept together so one cell costs one cache miss
    uint32_t now_ = 0;
    std::vector<Node> heap_;
};

// Coarse map of which parts of the chip the current batch already works in.
class Areas {
public:
    explicit Areas(const Problem& p) : w_(p.w / kTile + 1), taken_(size_t(w_) * (p.h / kTile + 1), 0) {}
    void start() { ++now_; }
    bool claim(Cell a, Cell b) { // false if the bounding box touches a claimed tile
        const int x1 = std::min(a.x, b.x) / kTile, x2 = std::max(a.x, b.x) / kTile;
        const int y1 = std::min(a.y, b.y) / kTile, y2 = std::max(a.y, b.y) / kTile;
        for (int y = y1; y <= y2; ++y) for (int x = x1; x <= x2; ++x) if (taken_[y * w_ + x] == now_) return false;
        for (int y = y1; y <= y2; ++y) for (int x = x1; x <= x2; ++x) taken_[y * w_ + x] = now_;
        return true;
    }
private:
    static constexpr int kTile = 8;
    int w_;
    std::vector<uint32_t> taken_;
    uint32_t now_ = 0;
};

Round measure(const Grid& g, const std::vector<Connection>& cs, size_t rerouted) {
    Round r{0, 0, rerouted};
    for (size_t e = 0; e < g.edges.size(); ++e) r.overflow += std::max(0, g.edges[e].used - g.cap(int(e)));
    for (const Connection& c : cs) r.wirelength += int64_t(c.path.size()) - 1;
    return r;
}
} // namespace

Result route(const Problem& p, const Options& opt) {
    if (opt.threads < 1 || opt.batch < 1) throw std::runtime_error("threads and batch must be at least 1");
    Result res;
    for (size_t i = 0; i < p.nets.size(); ++i)
        for (const auto& [a, b] : spanning_tree(p.nets[i].pins))
            res.connections.push_back({int(i), p.nets[i].pins[a], p.nets[i].pins[b], {}});
    std::vector<Connection>& cs = res.connections;

    Grid grid(p);
    ThreadPool pool(opt.threads);
    std::vector<Searcher> searchers(pool.size(), Searcher(p));
    std::vector<uint32_t> last_batch(grid.edges.size(), 0); // batch that last added a wire to each edge
    uint32_t batch_id = 0;
    Areas areas(p);
    std::vector<size_t> todo(cs.size());
    for (size_t i = 0; i < todo.size(); ++i) todo[i] = i;
    const auto shortest_first = [&](size_t i, size_t j) {
        const int a = distance(cs[i].a, cs[i].b), b = distance(cs[j].a, cs[j].b);
        return a != b ? a < b : i < j;
    };

    for (int round = 0;; ++round) {
        std::sort(todo.begin(), todo.end(), shortest_first);
        const int margin = round == 0 ? 0 : std::min(4 + round, 40);
        if (round == 0) { // every edge still costs 1, so the searches cannot affect each other
            pool.parallel_for(todo.size(), [&](size_t k, unsigned id) {
                Connection& c = cs[todo[k]];
                c.path = searchers[id].run(grid, c.a, c.b, margin);
            });
            for (const Connection& c : cs) grid.apply(c.path, +1);
        }
        std::vector<size_t> batch, waiting, later;
        for (size_t next = 0; round > 0 && (next < todo.size() || !waiting.empty());) {
            // Step 0: from the next few connections, pick ones in different parts of the
            // chip, because neighbours would compete for the same edges.
            while (waiting.size() < 8 * opt.batch && next < todo.size()) waiting.push_back(todo[next++]);
            batch.clear();
            later.clear();
            areas.start();
            for (size_t i : waiting) {
                if (batch.size() < opt.batch && areas.claim(cs[i].a, cs[i].b)) {
                    batch.push_back(i);
                    grid.apply(cs[i].path, -1); // rip up
                    cs[i].path.clear();
                } else later.push_back(i);
            }
            // Step 1, parallel: edge use is read-only here, so the threads need no locks.
            pool.parallel_for(batch.size(), [&](size_t k, unsigned id) {
                Connection& c = cs[batch[k]];
                c.path = searchers[id].run(grid, c.a, c.b, margin);
            });
            // Step 2, in a fixed order: accept each path, unless one accepted just before it
            // has filled an edge that it needs. Those connections are searched again in the
            // next batch. The first path is always accepted, so the loop always ends.
            ++batch_id;
            waiting.clear();
            for (size_t i : batch) {
                std::vector<int>& path = cs[i].path;
                bool clash = false;
                for (size_t k = 1; k < path.size() && !clash; ++k) {
                    const int e = grid.edge(path[k - 1], path[k]);
                    clash = last_batch[e] == batch_id && grid.edges[e].used >= grid.cap(e);
                }
                if (clash) { path.clear(); waiting.push_back(i); continue; }
                for (size_t k = 1; k < path.size(); ++k) last_batch[grid.edge(path[k - 1], path[k])] = batch_id;
                grid.apply(path, +1);
            }
            waiting.insert(waiting.end(), later.begin(), later.end());
        }
        res.rounds.push_back(measure(grid, cs, todo.size()));
        if (res.rounds.back().overflow == 0 || round == opt.max_rounds) return res;

        for (size_t e = 0; e < grid.edges.size(); ++e) {
            const int extra = grid.edges[e].used - grid.cap(int(e));
            if (extra > 0) grid.edges[e].history += 0.5f * float(extra);
        }
        grid.pressure = std::min(50.0f, grid.pressure == 0 ? 0.5f : grid.pressure * 1.3f);
        todo.clear();
        for (size_t i = 0; i < cs.size(); ++i)
            if (grid.overfull(cs[i].path)) todo.push_back(i);
    }
}
