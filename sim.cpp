#include "sim.hpp"
#include <thread>
#include <future>
#include <condition_variable>
#include <mutex>
#include <cmath>
#include <tuple>

namespace shift
{
World::World(int x, int y, int d, unsigned seed) : w(x), h(y), depth(d)
{
    if (w < 5 || h < 5 || depth < 4 || w > 26 || h > 26 || depth > 20)
    {
        throw std::invalid_argument("dimensions");
    }
    stacks.resize(w * (h + 2));
    int id = 100;
    for (int c = w; c < w * (h + 1); ++c)
    {
        for (int i = 0; i < depth - 1 - (c % 3 == 0); ++i)
        {
            stacks[c].push_back(id++);
        }
    }
    stacks[2 * w + 1] = {1, 11, 12};
    stacks[2 * w + 2] = {2, 13};
    for (int i = 3; i <= 8; ++i)
    {
        int c = 3 * w + i - 3;
        auto& stack = stacks[c];
        stack[(i - 3) % stack.size()] = i;
    }
    // Spread the catalogue across physical bins.
    int next = 0;
    for (auto& stack : stacks)
    {
        for (int bin : stack)
        {
            contents[bin] = bin <= 8 ? bin : 3 + (next++ % 6);
        }
    }
    for (int i = 0; i < 4; ++i)
    {
        contents[stacks[5 * w + i].front()] = 1 + i % 2;
    }
    if (seed)
    {
        // Shuffle both bin order and destination slots. Push from the bottom
        // so the distribution never introduces holes or exceeds capacity.
        std::mt19937 rng(seed);
        std::vector<int> bins, slots;
        for (int c = w; c < w * (h + 1); ++c)
        {
            bins.insert(bins.end(), stacks[c].begin(), stacks[c].end());
            stacks[c].clear();
            slots.insert(slots.end(), depth, c);
        }
        auto shuffle = [&](auto& values)
        {
            for (size_t n = values.size(); n > 1; --n)
            {
                std::swap(values[n - 1], values[rng() % n]);
            }
        };
        shuffle(bins);
        shuffle(slots);
        for (size_t i = 0; i < bins.size(); ++i)
        {
            stacks[slots[i]].push_back(bins[i]);
        }
    }
}

int World::source(int bin) const
{
    for (int i = 0; i < int(stacks.size()); ++i)
    {
        if (std::find(stacks[i].begin(), stacks[i].end(), bin) != stacks[i].end())
        {
            return i;
        }
    }
    return -1;
}

std::string World::label(int c) const
{
    if (c < 0)
    {
        return "w drodze";
    }
    if (c == station())
    {
        return "Wydanie";
    }
    if (c == receiving())
    {
        return "Przyjęcie";
    }
    return std::string(1, char('A' + c % w)) + std::to_string(c / w);
}

class Pool
{
    std::mutex mutex;
    std::condition_variable cv;
    std::deque<std::packaged_task<Plan()>> queue;
    bool stopping = false;
    std::vector<std::thread> threads;

public:
    explicit Pool(int n)
    {
        for (int i = 0; i < n; ++i)
        {
            threads.emplace_back(
                [this]
                {
                    for (;;)
                    {
                        std::unique_lock lock(mutex);
                        cv.wait(lock,
                                [this]
                                {
                                    return stopping || !queue.empty();
                                });
                        if (queue.empty())
                        {
                            return;
                        }
                        auto task = std::move(queue.front());
                        queue.pop_front();
                        lock.unlock();
                        task();
                    }
                });
        }
    }

    ~Pool()
    {
        {
            std::lock_guard lock(mutex);
            stopping = true;
        }
        cv.notify_all();
        for (auto& t : threads)
        {
            t.join();
        }
    }

    template <class F> auto submit(F f)
    {
        std::packaged_task<Plan()> task(std::move(f));
        auto result = task.get_future();
        {
            std::lock_guard lock(mutex);
            queue.push_back(std::move(task));
        }
        cv.notify_one();
        return result;
    }
};

// Private docks and the port have only one link to the storage grid.
static Plan propose(
    const World& world, const Robot& bot, Job job, const std::map<int, int>& release, int start)
{
    Plan p;
    int pos = bot.positionAfter(start), home = bot.home, w = world.w;
    int src = job.inbound() ? job.destination : world.source(job.bin);
    if (src < 0)
    {
        return p;
    }
    p.slots[src] = 0;
    auto move = [&](int delta)
    {
        pos += delta;
        p.path.push_back({pos, Move});
    };
    auto travel = [&](int c)
    {
        if (pos == c)
        {
            return;
        }
        if (pos < w)
        {
            move(w);
        }
        if (pos == world.station() || pos == world.receiving())
        {
            move(-w);
        }
        while (pos % w != c % w)
        {
            move(pos % w < c % w ? 1 : -1);
        }
        while (pos != c)
        {
            move(pos < c ? w : -w);
        }
    };
    auto visit = [&](int c, Action a, int b)
    {
        travel(c);
        for (int i = a == Serve ? 5 : 3; i; --i)
        {
            p.path.push_back({pos, a, b, i});
        }
    };
    auto& cost = p.cost;
    if (job.inbound())
    {
        p.slots[src] = 1;
        travel(world.receiving());
        cost.drive = int(p.path.size());
        visit(world.receiving(), Pickup, job.bin);
        travel(src);
        cost.transport = int(p.path.size()) - cost.drive - 3;
        visit(src, Drop, job.bin);
        cost.eta = int(p.path.size());
        travel(home);
        return p;
    }
    auto stack = world.stacks[src];
    cost.drive = std::abs(pos % w - src % w) + std::abs(pos / w - src / w);
    while (stack.back() != job.bin)
    {
        int dest = -1, best = 10000;
        for (int c = w; c < w * (world.h + 1); ++c)
        {
            if (c == src)
            {
                continue;
            }
            int used = p.slots.contains(c) ? p.slots.at(c) : 0;
            if (int(world.stacks[c].size()) + used >= world.depth)
            {
                continue;
            }
            int cost = 2 * (std::abs(c % w - src % w) + std::abs(c / w - src / w)) + (c != src + 1);
            if (release.contains(c) && release.at(c) > start)
            {
                continue;
            }
            if (cost < best)
            {
                best = cost;
                dest = c;
            }
        }
        if (dest < 0)
        {
            return {};
        }
        ++p.slots[dest];
        ++cost.blockers;
        visit(src, Lift, stack.back());
        visit(dest, Drop, stack.back());
        stack.pop_back();
    }
    if (!job.prep)
    {
        visit(src, Lift, job.bin);
        cost.relocate = int(p.path.size()) - cost.drive - 3;
        travel(world.station());
        cost.transport = std::abs(src % w - world.station() % w) + world.h + 1 - src / w;
        visit(world.station(), Serve, job.bin);
        cost.eta = int(p.path.size());
    }
    travel(home);
    if (job.prep)
    {
        cost.eta = int(p.path.size());
    }
    return p;
}

bool collision(int from, int to, int otherFrom, int otherTo)
{
    return to == otherTo || (from == otherTo && to == otherFrom);
}

// A snapshot includes committed future moves. Stacks are projected to their
// final order and cannot be used before their last reservation expires.
struct Schedule
{
    World final;
    std::vector<Robot> bots;
    std::vector<std::map<int, int>> releases;
    std::vector<int> readyAt;

    Schedule(const Engine& e) : final(e.world), bots(e.bots)
    {
        releases.resize(bots.size());
        for (const auto& bot : bots)
        {
            const auto& path = bot.plan.path;
            int cut = int(path.size());
            // Only the last empty return is replaceable. All handling and
            // previously promised arrival times stay committed.
            if (!path.empty() && !e.jobs[path.back().job].prep)
            {
                while (cut > 0 && path[cut - 1].job == path.back().job &&
                       (path[cut - 1].action == Move || path[cut - 1].action == Wait))
                {
                    --cut;
                }
            }
            readyAt.push_back(cut);
        }
        for (auto& j : e.jobs)
        {
            if (j.done < 0)
            {
                for (auto [cell, n] : j.slots)
                {
                    for (int i = 0; i < int(bots.size()); ++i)
                    {
                        int end = j.finish - e.tick;
                        if (j.owner == i)
                        {
                            end = std::min(end, readyAt[i]);
                        }
                        releases[i][cell] = std::max(releases[i][cell], end);
                    }
                }
            }
        }
        size_t length = 0;
        for (auto& b : bots)
        {
            length = std::max(length, b.plan.path.size());
        }
        for (size_t t = 0; t < length; ++t)
        {
            for (auto& b : bots)
            {
                if (t >= b.plan.path.size())
                {
                    continue;
                }
                auto s = b.plan.path[t];
                if (s.left != 1)
                {
                    continue;
                }
                auto& stack = final.stacks[s.cell];
                if (s.action == Lift)
                {
                    if (stack.empty() || stack.back() != s.bin)
                    {
                        throw std::logic_error("projection");
                    }
                    stack.pop_back();
                }
                if (s.action == Drop)
                {
                    stack.push_back(s.bin);
                }
                if (s.action == Serve)
                {
                    final.contents.erase(s.bin);
                }
            }
        }
    }

    bool overlaps(int robot, const Plan& plan, int start) const
    {
        for (int i = 0; i < int(bots.size()); ++i)
        {
            if (i != robot)
            {
                auto& q = bots[i].plan.path;
                int a = bots[robot].positionAfter(start);
                for (size_t k = 0; k < plan.path.size() && start + k < q.size(); ++k)
                {
                    size_t t = start + k;
                    int b = t ? q[t - 1].cell : bots[i].cell;
                    int x = plan.path[k].cell;
                    if (collision(a, x, b, q[t].cell))
                    {
                        return true;
                    }
                    a = x;
                }
            }
        }
        return false;
    }

    Plan evaluate(int robot, Job job, bool optimize) const
    {
        int src = job.inbound() ? job.destination : final.source(job.bin);
        if (src < 0)
        {
            return {};
        }
        auto& b = bots[robot];
        const auto& release = releases[robot];
        int ready = readyAt[robot];
        int earliest = std::max(ready, release.contains(src) ? release.at(src) : 0);
        std::set<int> starts{earliest};
        if (earliest < int(b.plan.path.size()))
        {
            starts.insert(int(b.plan.path.size()));
        }
        for (auto [c, end] : release)
        {
            if (end > earliest)
            {
                starts.insert(end);
            }
        }
        Plan best;
        for (int start : starts)
        {
            if (!best.slots.empty() && start >= best.cost.eta)
            {
                break;
            }
            Plan p = propose(final, b, job, release, start);
            if (p.slots.empty())
            {
                continue;
            }
            p.start = start;
            // An unblocked Manhattan route already reaches the lower bound.
            if (optimize && overlaps(robot, p, start))
            {
                if (!spaceTimeRoute(p, final, bots, robot, start, job.prep))
                {
                    continue;
                }
            }
            else
            {
                if (start < int(b.plan.path.size()) && overlaps(robot, p, start))
                {
                    continue;
                }
                while (overlaps(robot, p, p.start))
                {
                    ++p.start;
                }
                p.cost.wait = p.start;
                p.cost.eta += p.start;
            }
            if (best.slots.empty() || p.cost.eta < best.cost.eta)
            {
                best = std::move(p);
            }
        }
        return best;
    }
};

Engine::Engine(World initial, int count, int workers) : world(std::move(initial))
{
    if (count < 1 || count > world.w || workers < 1)
    {
        throw std::invalid_argument("robots/workers");
    }
    pool = std::make_shared<Pool>(workers);
    if (!world.contents.empty())
    {
        nextBin = world.contents.rbegin()->first + 1;
    }
    for (auto& stack : world.stacks)
    {
        for (int id : stack)
        {
            nextBin = std::max(nextBin, id + 1);
        }
    }
    for (int i = 0; i < count; ++i)
    {
        int dock = i * (world.w - 1) / std::max(1, count - 1);
        bots.push_back({dock, dock});
    }
}

bool Engine::locked(int cell) const
{
    return std::any_of(jobs.begin(), jobs.end(),
                       [cell](const Job& j)
                       {
                           return j.done < 0 && j.slots.contains(cell);
                       });
}

int Engine::freeSlots(int cell) const
{
    if (cell < world.w || cell >= world.w * (world.h + 1))
    {
        return 0;
    }
    for (auto& j : jobs)
    {
        if (!j.inbound() && j.done < 0 && j.slots.contains(cell))
        {
            return 0;
        }
    }
    return world.depth - nextLevel(cell) + 1;
}

int Engine::nextLevel(int cell) const
{
    int level = int(world.stacks.at(cell).size()) + 1;
    for (auto& j : jobs)
    {
        if (j.destination == cell && j.delivered < 0)
        {
            ++level;
        }
    }
    return level;
}

int Engine::receivingBin() const
{
    int bin = 0;
    size_t earliest = SIZE_MAX;
    for (auto& b : bots)
    {
        for (size_t t = 0; t < std::min(earliest, b.plan.path.size()); ++t)
        {
            auto& step = b.plan.path[t];
            if (step.action == Pickup)
            {
                earliest = t;
                bin = step.bin;
                break;
            }
        }
    }
    return bin;
}

bool Engine::receivingActive(int robot) const
{
    if (robot < 0 || robot >= int(bots.size()))
    {
        return false;
    }
    int index = bots[robot].job;
    return index >= 0 && jobs[index].inbound() && jobs[index].delivered < 0;
}

bool Engine::skipReceiving(int robot)
{
    if (!receivingActive(robot))
    {
        return false;
    }
    int index = bots[robot].job;
    while (jobs[index].delivered < 0 && tick < jobs[index].finish)
    {
        advance();
    }
    return jobs[index].delivered >= 0;
}

int Engine::receive(int product, int cell, int level)
{
    if (product < 1 || product > 8 || freeSlots(cell) <= 0 || level != nextLevel(cell))
    {
        return 0;
    }
    auto snapshot = std::make_shared<const Schedule>(*this);
    if (int(snapshot->final.stacks[cell].size()) + 1 != level)
    {
        return 0;
    }
    Job j{nextBin, tick, false, product};
    j.source = world.receiving();
    j.destination = cell;
    j.level = level;
    std::map<int, std::future<Plan>> options;
    for (int i = 0; i < int(bots.size()); ++i)
    {
        if (!avoidConflicts && i != int(jobs.size() % bots.size()))
        {
            continue;
        }
        options.emplace(i, pool->submit(
                               [snapshot, i, j, optimize = avoidConflicts]
                               {
                                   return snapshot->evaluate(i, j, optimize);
                               }));
    }
    Plan best;
    for (auto& [i, f] : options)
    {
        auto p = f.get();
        if (!p.slots.empty() && (j.owner < 0 || p.cost.eta < best.cost.eta))
        {
            j.owner = i;
            best = std::move(p);
        }
    }
    if (j.owner < 0 || snapshot->overlaps(j.owner, best, best.start))
    {
        return 0;
    }
    j.decision = best.cost;
    j.decision.pairs = int(options.size());
    world.contents.emplace(j.bin, product);
    incoming.insert(j.bin);
    commit(j, std::move(best));
    return nextBin++;
}

std::vector<int> Engine::receiveRandom(int count)
{
    std::vector<int> cells, added;
    for (int c = world.w; c < world.w * (world.h + 1); ++c)
    {
        if (freeSlots(c) > 0)
        {
            cells.push_back(c);
        }
    }
    while (!cells.empty() && int(added.size()) < count)
    {
        auto index = std::uniform_int_distribution<int>(0, int(cells.size()) - 1)(deliveryRandom);
        int c = cells[index];
        int sku = std::uniform_int_distribution<int>(1, 8)(deliveryRandom);
        int id = receive(sku, c, nextLevel(c));
        if (!id)
        {
            throw std::logic_error("delivery");
        }
        added.push_back(id);
        if (!freeSlots(c))
        {
            cells[index] = cells.back();
            cells.pop_back();
        }
    }
    return added;
}

int Engine::available(int product) const
{
    if (product <= 0)
    {
        return 0;
    }
    return int(std::count_if(world.contents.begin(), world.contents.end(),
                             [&](auto& entry)
                             {
                                 return entry.second == product &&
                                        !reserved.contains(entry.first) &&
                                        !incoming.contains(entry.first);
                             }));
}

bool Engine::order(int product, bool prep)
{
    if (!available(product))
    {
        return false;
    }
    auto snapshot = std::make_shared<const Schedule>(*this);

    struct Option
    {
        int robot, bin;
        std::future<Plan> result;
    };

    std::vector<Option> options;
    int copies = 0;
    for (auto [bin, sku] : snapshot->final.contents)
    {
        if (sku != product || reserved.contains(bin) || incoming.contains(bin))
        {
            continue;
        }
        ++copies;
        for (int i = 0; i < int(bots.size()); ++i)
        {
            // The teaching mode keeps the original fixed bin / robot order.
            if (!avoidConflicts && i != int(jobs.size() % bots.size()))
            {
                continue;
            }
            Job j{bin, tick, prep, product};
            options.push_back({i, bin,
                               pool->submit(
                                   [snapshot, i, j, optimize = avoidConflicts]
                                   {
                                       return snapshot->evaluate(i, j, optimize);
                                   })});
        }
        if (!avoidConflicts)
        {
            break;
        }
    }
    Plan best;
    int robot = -1, bin = 0;
    Decision stats;
    stats.copies = copies;
    stats.pairs = int(options.size());
    int nearest = 100000;
    for (auto& option : options)
    {
        Plan p = option.result.get();
        if (p.slots.empty())
        {
            continue;
        }
        auto& c = p.cost;
        if (std::tie(c.drive, c.eta) < std::tie(nearest, stats.nearestTime))
        {
            nearest = c.drive;
            stats.nearestTime = c.eta;
            stats.nearestBin = option.bin;
            stats.nearestRobot = option.robot;
            stats.nearestBlockers = c.blockers;
        }
        if (robot < 0 ||
            std::tie(c.eta, c.blockers, c.wait, option.robot, option.bin) <
                std::tie(best.cost.eta, best.cost.blockers, best.cost.wait, robot, bin))
        {
            best = std::move(p);
            robot = option.robot;
            bin = option.bin;
        }
    }
    if (robot < 0)
    {
        return false;
    }
    Job j{bin, tick, prep, product};
    j.owner = robot;
    j.source = snapshot->final.source(bin);
    j.decision = best.cost;
    j.decision.copies = stats.copies;
    j.decision.pairs = stats.pairs;
    j.decision.nearestTime = stats.nearestTime;
    j.decision.nearestBin = stats.nearestBin;
    j.decision.nearestRobot = stats.nearestRobot;
    j.decision.nearestBlockers = stats.nearestBlockers;
    int depart = best.start;
    // The dispatcher is the sole writer. Recheck the winning reservation
    // against the committed timeline before publishing any part of it.
    if (reserved.contains(bin) || world.contents.at(bin) != product ||
        snapshot->overlaps(robot, best, depart))
    {
        return false;
    }
    for (auto [cell, n] : best.slots)
    {
        const auto& release = snapshot->releases[robot];
        if (release.contains(cell) && release.at(cell) > depart)
        {
            return false;
        }
        if (int(snapshot->final.stacks[cell].size()) + n > world.depth)
        {
            return false;
        }
    }
    if (!prep)
    {
        reserved.insert(bin);
    }
    commit(j, std::move(best));
    return true;
}

void Engine::commit(Job j, Plan best)
{
    auto& b = bots[j.owner];
    j.slots = std::move(best.slots);
    int depart = best.start;
    int index = int(jobs.size());
    j.finish = tick + depart + int(best.path.size());
    if (best.path.empty())
    {
        j.done = tick;
        jobs.push_back(j);
        return;
    }
    if (depart < int(b.plan.path.size()))
    {
        int previous = b.plan.path.back().job;
        b.plan.path.resize(depart);
        jobs[previous].finish = tick + depart;
        if (depart == 0)
        {
            jobs[previous].done = tick;
            b.job = -1;
            b.reason.clear();
            b.plan.slots.clear();
        }
    }
    if (depart > int(b.plan.path.size()) || best.cost.routeWait || best.cost.extraMoves ||
        best.cost.returnDelay)
    {
        ++conflicts;
    }
    while (int(b.plan.path.size()) < depart)
    {
        b.plan.path.push_back({b.home, Wait, 0, 1, index});
    }
    for (auto step : best.path)
    {
        step.job = index;
        b.plan.path.push_back(step);
    }
    jobs.push_back(j);
}

bool Engine::idle() const
{
    return std::all_of(jobs.begin(), jobs.end(),
                       [](auto& j)
                       {
                           return j.done >= 0;
                       });
}

void Engine::generateWork()
{
    if (tick < nextEvent)
    {
        return;
    }
    int pending = 0;
    for (auto& bot : bots)
    {
        if (!bot.plan.path.empty())
        {
            ++pending;
        }
    }
    if (pending && std::count_if(jobs.begin(), jobs.end(),
                                 [](auto& j)
                                 {
                                     return j.done < 0;
                                 }) >= int(bots.size()) + 1)
    {
        return;
    }
    nextEvent = tick + 10 + int(demand() % 9);
    // Alternate demand and replenishment around the initial fill level.
    int target = world.w * world.h * world.depth * 2 / 3;
    int projected = int(world.contents.size() - reserved.size());
    if (projected < target)
    {
        int sku = 1, lowest = 100000;
        int stock[9] = {};
        for (auto [bin, p] : world.contents)
        {
            if (p >= 1 && p <= 8 && !reserved.contains(bin))
            {
                ++stock[p];
            }
        }
        for (int p = 1; p <= 8; ++p)
        {
            int score = stock[p] - (p == popularProduct() ? 2 : 0);
            if (score < lowest)
            {
                lowest = score;
                sku = p;
            }
        }
        std::vector<int> free;
        for (int c = world.w; c < world.w * (world.h + 1); ++c)
        {
            if (freeSlots(c) > 0)
            {
                free.push_back(c);
            }
        }
        if (!free.empty())
        {
            int cell = free[demand() % free.size()];
            if (receive(sku, cell, nextLevel(cell)))
            {
                return;
            }
        }
    }
    int first = demand() % 2 ? popularProduct() : 1 + int(demand() % 8);
    for (int i = 0; i < 8; ++i)
    {
        if (order(1 + (first - 1 + i) % 8))
        {
            return;
        }
    }
}

void Engine::advance()
{
    if (automatic)
    {
        generateWork();
    }
    ++tick;
    for (auto& b : bots)
    {
        if (b.plan.path.empty())
        {
            continue;
        }
        auto s = b.plan.path.front();
        switch (s.action)
        {
        case Move:
            ++b.activity.travel;
            break;
        case Wait:
            ++b.activity.waiting;
            break;
        case Serve:
            ++b.activity.service;
            break;
        case Lift:
        case Drop:
        case Pickup:
            ++b.activity.handling;
            break;
        }
        b.job = s.job;
        auto& j = jobs[b.job];
        b.plan.slots = j.slots;
        b.plan.path.pop_front();
        b.cell = s.cell;
        b.reason.clear();
        if (s.action == Wait)
        {
            b.reason = b.cell != b.home ? "Czeka na wolny tor"
                       : j.inbound()    ? "Czeka na przyjęcie"
                                        : "Czeka na trasę / wydanie";
            for (auto& prior : jobs)
            {
                if (&prior == &j)
                {
                    break;
                }
                if (prior.finish >= tick && prior.slots.contains(j.stackCell()))
                {
                    b.reason = "Czeka na kolumnę " + world.label(j.stackCell());
                }
            }
        }
        if (s.left != 1)
        {
            continue;
        }
        auto& stack = world.stacks[s.cell];
        if (s.action == Pickup)
        {
            if (s.cell != world.receiving() || b.cargo || !incoming.contains(s.bin) ||
                s.bin != j.bin)
            {
                throw std::logic_error("pickup");
            }
            b.cargo = s.bin;
        }
        if (s.action == Lift)
        {
            if (b.cargo || stack.empty() || stack.back() != s.bin)
            {
                throw std::logic_error("lift");
            }
            b.cargo = s.bin;
            stack.pop_back();
        }
        if (s.action == Serve)
        {
            if (b.cargo != j.bin || s.cell != world.station())
            {
                throw std::logic_error("service");
            }
            if (world.contents.at(j.bin) != j.product || !reserved.erase(j.bin))
            {
                throw std::logic_error("stock reservation");
            }
            world.contents.erase(j.bin);
            b.cargo = 0;
            ++served;
            j.delivered = tick;
        }
        if (s.action == Drop)
        {
            if (b.cargo != s.bin || int(stack.size()) >= world.depth)
            {
                throw std::logic_error("drop");
            }
            if (j.inbound())
            {
                if (s.cell != j.destination || int(stack.size()) + 1 != j.level ||
                    !incoming.erase(s.bin))
                {
                    throw std::logic_error("receiving level");
                }
                j.delivered = tick;
            }
            stack.push_back(b.cargo);
            b.cargo = 0;
            if (s.bin != j.bin)
            {
                ++shifts;
            }
        }
        if (tick == j.finish)
        {
            j.done = tick;
            b.job = -1;
            b.plan.slots.clear();
        }
    }
}
} // namespace shift
