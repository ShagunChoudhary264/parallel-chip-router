#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
#include "router.h"

int main(int argc, char** argv) try {
    std::string input, output;
    Options opt;
    opt.threads = std::max(1u, std::thread::hardware_concurrency());
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto value = [&] { if (++i >= argc) throw std::runtime_error("missing value for " + a); return std::string(argv[i]); };
        if (a == "-j") opt.threads = std::stoi(value());
        else if (a == "-b") opt.batch = std::stoi(value());
        else if (a == "-r") opt.max_rounds = std::stoi(value());
        else if (a == "-o") output = value();
        else if (input.empty() && a[0] != '-') input = a;
        else throw std::runtime_error("unknown argument " + a);
    }
    if (input.empty()) {
        std::cerr << "usage: router <problem.txt> [-o routes.txt] [-j threads] [-r max_rounds] [-b batch]\n";
        return 2;
    }
    std::ifstream in(input);
    if (!in) throw std::runtime_error("cannot open " + input);
    const Problem p = read_problem(in);
    const auto t0 = std::chrono::steady_clock::now();
    const Result r = route(p, opt);
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    for (size_t i = 0; i < r.rounds.size(); ++i)
        std::printf("round %2zu  overflow %8lld  wirelength %10lld  routed %zu\n", i, (long long)r.rounds[i].overflow,
                    (long long)r.rounds[i].wirelength, r.rounds[i].rerouted);
    std::printf("%zu nets, %zu connections, %u threads, %.3f s\n", p.nets.size(), r.connections.size(), opt.threads, s);
    if (!output.empty()) {
        std::ofstream out(output);
        for (const Connection& c : r.connections) { // one line per connection: net, then cells
            out << p.nets[c.net].name;
            for (int cell : c.path) out << ' ' << cell % p.w << ' ' << cell / p.w;
            out << '\n';
        }
        if (!out) throw std::runtime_error("cannot write " + output);
    }
    return r.rounds.back().overflow == 0 ? 0 : 1;
} catch (const std::exception& e) {
    std::cerr << "error: " << e.what() << '\n';
    return 2;
}
