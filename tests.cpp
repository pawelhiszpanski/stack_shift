#include "sim.hpp"
#include "analytics.hpp"
#include <sstream>
#include <iostream>
#include <set>
using namespace shift;

static void check(bool passed, const char* expression)
{
    if (!passed)
    {
        throw std::runtime_error(expression);
    }
}

#define CHECK(x) check(static_cast<bool>(x), #x)

static std::set<int> inventory(const Engine& e)
{
    std::set<int> ids;
    for (auto& s : e.world.stacks)
    {
        CHECK(int(s.size()) <= e.world.depth);
        for (int id : s)
        {
            CHECK(ids.insert(id).second);
        }
    }
    for (auto& b : e.bots)
    {
        if (b.cargo)
        {
            CHECK(ids.insert(b.cargo).second);
        }
    }
    for (int id : e.incoming)
    {
        CHECK(e.world.source(id) < 0);
        ids.insert(id);
    }
    return ids;
}

static std::vector<int> run(Engine& e, bool inject = false)
{
    auto ids = inventory(e);
    std::vector<int> trace;
    while (!e.idle())
    {
        CHECK(e.tick < 3000);
        std::vector<int> old;
        for (auto& b : e.bots)
        {
            old.push_back(b.cell);
        }
        e.advance();
        if (inject && e.tick == 7)
        {
            e.order(1);
        }
        for (auto& j : e.jobs)
        {
            if (j.delivered == e.tick)
            {
                CHECK(j.delivered - j.arrival == j.decision.eta);
                CHECK(j.decision.eta == j.decision.wait + j.decision.drive + j.decision.relocate +
                                            j.decision.transport + (j.inbound() ? 6 : 8));
                if (j.inbound())
                {
                    CHECK(e.world.source(j.bin) == j.destination && !e.incoming.contains(j.bin));
                }
                else
                {
                    CHECK(ids.erase(j.bin) == 1 && !e.world.contents.contains(j.bin));
                }
            }
        }
        CHECK(ids == inventory(e));
        for (size_t i = 0; i < old.size(); ++i)
        {
            auto& b = e.bots[i];
            int d = std::abs(old[i] - b.cell);
            CHECK(d <= 1 || d == e.world.w);
            trace.insert(trace.end(), {b.cell, b.cargo, b.job, e.served, e.shifts});
            for (size_t k = 0; k < i; ++k)
            {
                int c = e.bots[k].cell;
                CHECK(c != b.cell);
                CHECK(old[i] != c || old[k] != b.cell);
            }
        }
    }
    return trace;
}

static void checkRouting()
{
    World grid;
    // A1 -> D1 via B1. The other robot clears B1 downwards.
    auto route = [&](int origin, std::vector<int> traffic)
    {
        std::vector<Robot> bots{{0, 0}, {origin, 4}};
        for (int c : traffic)
        {
            bots[1].plan.path.push_back({c, Move});
        }
        Plan p;
        p.path = {{8, Lift, 1, 3}, {8, Lift, 1, 2}, {8, Lift, 1, 1}, {grid.station(), Serve, 1, 1}};
        CHECK(spaceTimeRoute(p, grid, bots, 0, 0));
        int prev = 0, lifts = 0, services = 0, t = 0;
        for (auto step : p.path)
        {
            if (t < int(traffic.size()))
            {
                CHECK(!collision(prev, step.cell, t ? traffic[t - 1] : origin, traffic[t]));
            }
            if (step.action == Lift)
            {
                CHECK(step.cell == 8 && step.left == 3 - lifts);
                ++lifts;
            }
            if (step.action == Serve)
            {
                CHECK(step.cell == grid.station() && step.left == 5 - services);
                ++services;
            }
            prev = step.cell;
            ++t;
        }
        CHECK(prev == 0 && lifts == 3 && services == 5);
        return p;
    };
    auto direct = route(4, {});
    CHECK(direct.cost.eta == 18 && direct.cost.drive == 4);
    auto brief = route(6, {6, 6, 11, 16, 21, 26});
    CHECK(brief.cost.routeWait == 1 && brief.cost.extraMoves == 0 && brief.cost.eta == 19);
    auto detour = route(6, {6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6});
    CHECK(detour.cost.extraMoves == 2 && detour.cost.routeWait == 0 && detour.cost.eta == 20);
    auto swap = route(7, {7, 7, 6, 11, 16, 21, 26});
    CHECK(swap.cost.eta >= 20);
    // D1 is free on arrival, but taken during the three-tick lift.
    auto blockedLift = route(9, {9, 9, 9, 9, 8, 7, 6, 11});
    CHECK(blockedLift.cost.eta >= 20);
    std::cout << "A* direct " << direct.cost.eta << ", wait " << brief.cost.eta << ", detour "
              << detour.cost.eta << "\n";
}

int main()
{
    auto report = benchmark({7821, 5, 5, 4, 50, 12, 600});
    auto replay = benchmark(report.config);
    CHECK(report.demand == replay.demand);
    for (int i = 0; i < 3; ++i)
    {
        const auto& row = report.rows[i];
        CHECK(row.issued == 50 && row.latest <= row.ticks && row.utilization > 0 &&
              row.utilization <= 100);
        CHECK(row.deliveryTimes == replay.rows[i].deliveryTimes);
        std::cout << "Mode " << i << " mean " << row.mean << " last " << row.latest << std::endl;
    }
    std::ostringstream csv;
    exportCsv(csv, report);
    CHECK(csv.str().find("dual_optimized") != std::string::npos);
    Engine sample;
    CHECK(sample.order(8));
    run(sample);
    auto metrics = measure(sample);
    CHECK(metrics.mean == 16 && metrics.issued == 1 && metrics.received == 0);
    CHECK(sample.bots[0].activity.service == 5 && sample.bots[0].activity.handling == 3);
    for (int count : {1, 2})
    {
        Engine autoRun(World(5, 5, 4, 7821), count);
        autoRun.automatic = true;
        for (int t = 0; t < 1200; ++t)
        {
            autoRun.advance();
        }
        autoRun.automatic = false;
        auto size = autoRun.jobs.size();
        run(autoRun);
        CHECK(autoRun.jobs.size() == size && autoRun.served > 10 && size > autoRun.served);
        CHECK(inventory(autoRun).size() == autoRun.world.contents.size());
        std::cout << "Auto " << count << " robots: " << autoRun.served << " orders, "
                  << size - autoRun.served << " deliveries\n";
    }
    checkRouting();
    for (int a = 1; a <= 8; ++a)
    {
        for (int b = 1; b <= 8; ++b)
        {
            Engine traffic;
            CHECK(traffic.order(a) && traffic.order(b));
            auto d = traffic.jobs.back().decision;
            if (a == 8 && b == 8)
            {
                CHECK(d.rerouted && d.extraMoves == 2 && d.routeWait == 2 && d.eta == 24);
            }
            run(traffic);
        }
    }
    World layout(5, 5, 4, 7821), same(5, 5, 4, 7821), different(5, 5, 4, 7822);
    CHECK(layout.stacks == same.stacks && layout.stacks != different.stacks);
    CHECK(layout.contents == World().contents);
    Engine seeded(layout);
    CHECK(inventory(seeded).size() == 67);
    for (int p = 1; p <= 8; ++p)
    {
        CHECK(seeded.order(p));
    }
    run(seeded);
    CHECK(seeded.served == 8);
    Engine supply;
    CHECK(!supply.receive(1, 0, 1) && !supply.receive(1, supply.world.station(), 1));
    CHECK(!supply.receive(1, 12, 2) && !supply.receive(1, 12, 4));
    CHECK(!supply.receive(9, 12, 3));
    int fresh = supply.receive(1, 12, 3);
    CHECK(fresh && supply.receivingBin() == fresh && supply.available(1) == 3);
    CHECK(supply.world.source(fresh) < 0 && !supply.skipReceiving(0));
    while (!supply.bots[0].cargo && supply.tick < 20)
    {
        supply.advance();
    }
    CHECK(supply.bots[0].cargo == fresh && supply.bots[0].cell == supply.world.receiving());
    CHECK(supply.skipReceiving(0) && supply.tick == supply.jobs[0].decision.eta);
    CHECK(supply.world.source(fresh) == 12 && supply.available(1) == 4 && !supply.skipReceiving(0));
    CHECK(supply.order(1) && supply.jobs.back().bin == fresh);
    CHECK(!supply.receive(1, 12, 4));
    supply.advance();
    auto lockedStack = supply.world.stacks[12];
    auto delivery = supply.receiveRandom(10);
    CHECK(delivery.size() == 10 && supply.world.stacks[12] == lockedStack);
    CHECK(supply.receive(8, 12, 4) == 0);
    run(supply);
    CHECK(!supply.world.contents.contains(fresh) && supply.world.stacks[12].size() == 2);
    CHECK(supply.receive(1, 12, 3) > fresh);
    Engine skipped, normal;
    for (auto* e : {&skipped, &normal})
    {
        CHECK(e->receive(8, 11, 4));
        CHECK(e->order(7));
        CHECK(e->jobs[0].owner != e->jobs[1].owner);
        e->advance();
    }
    CHECK(skipped.skipReceiving(skipped.jobs[0].owner));
    while (normal.tick < skipped.tick)
    {
        normal.advance();
    }
    CHECK(skipped.world.stacks == normal.world.stacks &&
          skipped.world.contents == normal.world.contents);
    CHECK(skipped.served == normal.served && skipped.reserved == normal.reserved);
    for (int i = 0; i < 2; ++i)
    {
        CHECK(skipped.bots[i].cell == normal.bots[i].cell &&
              skipped.bots[i].cargo == normal.bots[i].cargo);
    }
    CHECK(run(skipped) == run(normal));
    Engine fill, repeat;
    CHECK(fill.receiveRandom(100).size() == 33);
    CHECK(repeat.receiveRandom(100).size() == 33);
    CHECK(fill.incoming.size() == 33 && fill.receiveRandom(1).empty());
    run(fill);
    run(repeat);
    CHECK(fill.incoming.empty() && fill.served == 0 && fill.shifts == 0);
    CHECK(fill.world.contents == repeat.world.contents && fill.world.stacks == repeat.world.stacks);
    CHECK(inventory(fill).size() == 100 && fill.receiveRandom(1).empty());
    CHECK(!fill.receive(1, 12, 5));
    CHECK(collision(3, 4, 5, 4));
    CHECK(collision(3, 4, 4, 3));
    CHECK(collision(3, 4, 4, 4));
    CHECK(!collision(3, 4, 4, 5));
    for (int width : {5, 6})
    {
        World crossing(width, 5, 4);
        crossing.contents.clear();
        crossing.contents[crossing.stacks[2 * width - 2].back()] = 1;
        crossing.contents[crossing.stacks[width + 1].back()] = 2;
        Engine traffic(crossing);
        traffic.avoidConflicts = false;
        traffic.order(1);
        traffic.order(2);
        traffic.advance();
        CHECK(traffic.bots[1].reason.find("tras") != std::string::npos);
        run(traffic);
        CHECK(traffic.served == 2);
    }
    for (bool optimize : {false, true})
    {
        for (bool returning : {false, true})
        {
            Engine chain({}, 1);
            chain.avoidConflicts = optimize;
            CHECK(chain.order(8));
            int handoff = chain.jobs.front().decision.eta;
            if (returning)
            {
                ++handoff;
                while (chain.tick < handoff)
                {
                    chain.advance();
                }
            }
            CHECK(chain.order(7));
            CHECK(chain.jobs.front().finish == handoff);
            CHECK(chain.bots.front().plan.path[handoff - chain.tick].job == 1);
            run(chain);
            CHECK(chain.served == 2 && chain.jobs.front().done == handoff);
            CHECK(chain.bots.front().cell == chain.bots.front().home);
        }
    }
    Engine handover({}, 1);
    CHECK(handover.receive(1, 12, 3));
    handover.advance();
    CHECK(handover.skipReceiving(0));
    CHECK(handover.order(1));
    CHECK(handover.jobs.back().decision.drive == 0);
    run(handover);
    Engine single({}, 1);
    single.avoidConflicts = false;
    single.order(1);
    run(single);
    CHECK(single.shifts == 2 && single.served == 1 && single.world.stacks[11].empty());
    CHECK(single.world.stacks[12] == std::vector<int>({2, 13, 12, 11}));
    CHECK(!single.world.contents.contains(1) && single.available(1) == 2);
    CHECK(single.world.contents.at(12) == 8 && single.world.source(12) == 12);
    Engine transit({}, 1);
    transit.avoidConflicts = false;
    transit.order(1);
    for (int t = 0; t < 6; ++t)
    {
        transit.advance();
    }
    CHECK(transit.bots[0].cargo == 12 && transit.world.source(12) == -1);
    transit.avoidConflicts = true;
    while (transit.order(8))
    {
    }
    CHECK(transit.reserved.contains(12));
    run(transit);
    CHECK(transit.served == 10 && !transit.world.contents.contains(12));
    std::cout << "single " << single.tick << " ticks\n";
    Engine conflict;
    conflict.avoidConflicts = false;
    conflict.order(1);
    conflict.order(2);
    conflict.advance();
    CHECK(conflict.bots[1].reason.find("C2") != std::string::npos);
    run(conflict);
    CHECK(conflict.shifts == 5 && conflict.served == 2);
    std::cout << "C2 " << conflict.tick << " ticks, 5 relocations\n";
    Engine smart;
    smart.order(1);
    smart.order(2);
    smart.advance();
    for (auto& j : smart.jobs)
    {
        std::cout << "R" << j.owner + 1 << " bin " << j.bin << " time " << j.decision.eta
                  << " wait " << j.decision.wait << std::endl;
    }
    CHECK(!smart.bots[0].plan.slots.contains(12));
    run(smart);
    std::cout << "smart " << smart.tick << " ticks, " << smart.shifts << " relocations\n";
    CHECK(smart.tick < conflict.tick && smart.served == 2 && smart.shifts < 5);
    World right;
    right.contents.clear();
    int close = right.stacks[9].back();
    right.contents[close] = 8;
    right.contents[right.stacks[5].front()] = 8;
    Engine choose(right);
    CHECK(choose.order(8));
    CHECK(choose.jobs[0].owner == 1 && choose.jobs[0].bin == close);
    run(choose);
    for (bool optimized : {false, true})
    {
        Engine mouse;
        mouse.avoidConflicts = optimized;
        CHECK(mouse.order(7));
        auto& job = mouse.jobs.front();
        CHECK(job.owner == 0 && job.bin == (optimized ? 104 : 7));
        CHECK(mouse.world.label(job.source) == (optimized ? "B1" : "E3"));
        CHECK(job.decision.blockers == (optimized ? 0 : 1));
        CHECK(job.decision.pairs == (optimized ? 22 : 1));
        run(mouse);
        CHECK(job.delivered == (optimized ? 16 : 28));
        std::cout << "Mouse #" << job.bin << " delivered at " << job.delivered << "\n";
    }
    for (int p = 1; p <= 8; ++p)
    {
        Engine trial;
        CHECK(trial.order(p));
        auto& j = trial.jobs.front();
        auto& d = j.decision;
        std::cout << p << " R" << j.owner + 1 << " #" << j.bin << " " << trial.world.label(j.source)
                  << " pairs " << d.pairs << " drive " << d.drive << " reloc " << d.relocate
                  << " transport " << d.transport << " eta " << d.eta << " nearest "
                  << d.nearestTime << std::endl;
        CHECK(d.pairs == 2 * d.copies && d.eta <= d.nearestTime);
        if (p == 8)
        {
            CHECK(d.pairs == 18 && d.eta == 16 && d.nearestTime == 24);
            CHECK(d.blockers == 0 && d.nearestBlockers == 1);
        }
        run(trial);
    }
    Engine stock;
    int total = 0;
    for (int p = 1; p <= 8; ++p)
    {
        total += stock.available(p);
    }
    CHECK(total == inventory(stock).size());
    int lights = stock.available(8);
    std::cout << total << " items, " << lights << " flashlights\n";
    CHECK(lights > 1 && lights < 10);
    for (int n = 0; n < lights; ++n)
    {
        CHECK(stock.order(8));
    }
    CHECK(!stock.order(8) && stock.available(8) == 0 && stock.reserved.size() == lights);
    run(stock);
    CHECK(stock.served == lights && stock.reserved.empty() && !stock.order(8));
    for (auto& j : stock.jobs)
    {
        CHECK(!stock.world.contents.contains(j.bin));
    }
    for (int p = 1; p <= 8; ++p)
    {
        while (stock.order(p))
        {
        }
    }
    run(stock);
    CHECK(stock.served == total && stock.reserved.empty() && stock.world.contents.empty());
    CHECK(inventory(stock).empty());
    int only = stock.receive(8, 11, 1);
    CHECK(only && !stock.order(8));
    run(stock);
    CHECK(only && stock.available(8) == 1 && stock.order(8));
    CHECK(stock.jobs.back().bin == only);
    run(stock);
    CHECK(stock.world.contents.empty());
    World deep(5, 5, 10);
    auto& stack = deep.stacks[7];
    stack = {9010, 9011, 9012, 9013, 9014, 9015, 9016, 9017, 9018, 9019};
    deep.contents = {{9010, 1}};
    Engine large(deep);
    large.order(1);
    run(large);
    CHECK(large.shifts == 9 && large.served == 1);
    std::vector<int> reference;
    for (int n : {1, 2, 4, 2})
    {
        Engine e({}, 2, n);
        for (int id : {1, 7, 2, 4, 5, 3, 6, 8})
        {
            e.order(id);
        }
        auto trace = run(e, true);
        CHECK(e.served == 9);
        CHECK(e.world.contents.size() == 58);
        if (reference.empty())
        {
            reference = trace;
        }
        CHECK(reference == trace);
    }
    World full;
    for (int c = 5; c < 30; ++c)
    {
        full.stacks[c].resize(4, 999);
    }
    Engine blocked(full);
    CHECK(!blocked.order(1));
    blocked.advance();
    CHECK(blocked.bots[0].plan.path.empty() && blocked.world.stacks == full.stacks);
    std::cout << "deep, collisions, capacity, replay OK\n";
}
