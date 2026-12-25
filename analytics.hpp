#pragma once
#include "sim.hpp"
#include <array>
#include <ostream>

namespace shift
{
struct Metrics
{
    int ticks = 0, issued = 0, received = 0, latest = 0, longest = 0;
    int distance = 0, waiting = 0, relocations = 0, reroutes = 0;
    double mean = 0, utilization = 0;
    std::vector<int> deliveryTimes;
};

Metrics measure(const Engine& e);

struct Experiment
{
    unsigned seed;
    int width, height, depth;
    int orders = 25, interval = 8, horizon = 600;
};

struct Report
{
    Experiment config;
    std::vector<int> demand;
    std::array<Metrics, 3> rows;
};

Report benchmark(Experiment config);
void exportCsv(std::ostream& out, const Report& report);
} // namespace shift
