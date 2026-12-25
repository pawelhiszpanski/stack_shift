#include "sim.hpp"
#include <cmath>
#include <queue>
#include <tuple>

namespace shift
{
namespace
{
struct Node
{
    int cell;
    int time;
    int stage;
    int parent;
    int delivered;
    Step step;
    int moves = 0;
};
} // namespace

bool spaceTimeRoute(Plan& plan,
                    const World& world,
                    const std::vector<Robot>& bots,
                    int robot,
                    int start,
                    bool preparation)
{
    // Keep the bin choices and their order. A service operation is one
    // transition occupying the same cell for its entire duration.
    std::vector<Step> tasks;
    for (auto step : plan.path)
    {
        if (step.action == Move || step.action == Wait || step.left != 1)
        {
            continue;
        }
        step.left = step.action == Serve ? 5 : 3;
        tasks.push_back(step);
    }
    if (tasks.empty())
    {
        return plan.path.empty();
    }
    const int home = bots.at(robot).home, w = world.w, n = int(tasks.size());
    auto distance = [w](int a, int b)
    {
        return std::abs(a % w - b % w) + std::abs(a / w - b / w);
    };
    // Lower bound through every remaining operation, ignoring traffic.
    std::vector<int> tail(n);
    for (int i = n - 1; i >= 0; --i)
    {
        tail[i] = tasks[i].left;
        if (i + 1 < n)
        {
            tail[i] += distance(tasks[i].cell, tasks[i + 1].cell) + tail[i + 1];
        }
    }
    const int back = distance(tasks.back().cell, home);
    const int origin = bots[robot].positionAfter(start);
    const int minimum = distance(origin, tasks.front().cell) + tail.front();
    int clear = start;
    for (auto& bot : bots)
    {
        clear = std::max(clear, int(bot.plan.path.size()));
    }
    // Waiting at the private dock until traffic clears is a feasible bound.
    const int horizon = clear + minimum + back;
    auto safe = [&](int from, int to, int t)
    {
        for (int i = 0; i < int(bots.size()); ++i)
        {
            if (i != robot)
            {
                const auto& q = bots[i].plan.path;
                if (t >= int(q.size()))
                {
                    continue; // returned to its private dock
                }
                int prev = t ? q[t - 1].cell : bots[i].cell;
                if (collision(from, to, prev, q[t].cell))
                {
                    return false;
                }
            }
        }
        return true;
    };

    // Lexicographic A*: earliest handoff, then earliest return, then
    // fewest moves, deeper progress and fixed insertion order for ties.
    using Key = std::tuple<int, int, int, int, int>;
    std::priority_queue<Key, std::vector<Key>, std::greater<Key>> open;
    std::set<std::tuple<int, int, int>> closed;
    std::vector<Node> nodes;
    auto push = [&](Node v)
    {
        int remaining = v.stage < n ? distance(v.cell, tasks[v.stage].cell) + tail[v.stage] : 0;
        int finish = v.time + remaining + (v.stage < n ? back : distance(v.cell, home));
        if (finish > horizon)
        {
            return;
        }
        int eta = preparation ? finish : v.stage < n ? v.time + remaining : v.delivered;
        if (v.parent >= 0)
        {
            v.moves = nodes[v.parent].moves + (v.step.action == Move);
        }
        open.emplace(eta, finish, v.moves, -v.time, int(nodes.size()));
        nodes.push_back(v);
    };
    push({origin, start, 0, -1, -1, {origin, Wait}});
    while (!open.empty())
    {
        int index = std::get<4>(open.top());
        open.pop();
        Node v = nodes[index];
        if (!closed.emplace(v.cell, v.time, v.stage).second)
        {
            continue;
        }
        if (v.stage == n && v.cell == home)
        {
            plan.path.clear();
            plan.start = start;
            for (int i = index; nodes[i].parent >= 0; i = nodes[i].parent)
            {
                Step step = nodes[i].step;
                int duration = step.left;
                for (int k = 1; k <= duration; ++k)
                {
                    step.left = k;
                    plan.path.push_front(step);
                }
            }
            auto& d = plan.cost;
            d.rerouted = true;
            d.eta = preparation ? v.time : v.delivered;
            d.returnDelay = v.time - v.delivered - back;
            d.drive = d.transport = d.routeWait = 0;
            int stage = 0;
            for (auto& step : plan.path)
            {
                if (stage == n && !preparation)
                {
                    break;
                }
                if (step.action == Wait)
                {
                    ++d.routeWait;
                }
                else if (step.action == Move)
                {
                    if (stage == 0)
                    {
                        ++d.drive;
                    }
                    else if (stage == n - 1)
                    {
                        ++d.transport;
                    }
                }
                else if (step.left == 1)
                {
                    ++stage;
                }
            }
            d.wait = start + d.routeWait;
            d.extraMoves = v.delivered - start - minimum - d.routeWait;
            if (preparation)
            {
                d.extraMoves += v.time - v.delivered - back;
            }
            d.relocate = d.eta - d.wait - d.drive - d.transport -
                         (preparation                    ? 0
                          : tasks.back().action == Serve ? 8
                                                         : 6);
            return true;
        }
        if (v.stage < n && v.cell == tasks[v.stage].cell)
        {
            Step task = tasks[v.stage];
            bool free = true;
            for (int k = 0; k < task.left; ++k)
            {
                if (!safe(v.cell, v.cell, v.time + k))
                {
                    free = false;
                    break;
                }
            }
            int end = v.time + task.left;
            if (free)
            {
                push({v.cell, end, v.stage + 1, index, v.stage + 1 == n ? end : -1, task});
            }
        }
        // Only vertical links join the grid to the two ports and private docks.
        int goal = v.stage < n ? tasks[v.stage].cell : home;
        for (int delta : {-1, 1, -w, w, 0})
        {
            int to = v.cell + delta;
            if (to < 0 || to >= int(world.stacks.size()))
            {
                continue;
            }
            if (std::abs(delta) == 1 && (to / w != v.cell / w || to / w < 1 || to / w > world.h))
            {
                continue;
            }
            if (to != v.cell && (to < w || to / w > world.h) && to != home && to != goal)
            {
                continue;
            }
            if (!safe(v.cell, to, v.time))
            {
                continue;
            }
            push({to, v.time + 1, v.stage, index, v.delivered, {to, delta ? Move : Wait}});
        }
    }
    return false;
}
} // namespace shift
