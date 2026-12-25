#pragma once
#include <vector>
#include <deque>
#include <string>
#include <algorithm>
#include <stdexcept>
#include <map>
#include <memory>
#include <set>
#include <random>

namespace shift
{
enum Action
{
    Move,
    Lift,
    Drop,
    Serve,
    Wait,
    Pickup
};

struct Step
{
    int cell;
    Action action;
    int bin = 0;
    int left = 1;
    int job = -1;
};

struct World
{
    int w;
    int h;
    int depth;
    std::vector<std::vector<int>> stacks;
    // Stable bin ID -> product ID until dispatch at the station.
    std::map<int, int> contents;

    int station() const
    {
        return (h + 1) * w + w / 2;
    }

    int receiving() const
    {
        return (h + 1) * w;
    }

    int source(int bin) const;
    std::string label(int cell) const;
    World(int x = 5, int y = 5, int d = 4, unsigned seed = 0);
};

struct Decision
{
    bool rerouted = false;
    int extraMoves = 0;
    int routeWait = 0;
    int returnDelay = 0;
    int copies = 0;
    int pairs = 0;
    int drive = 0;
    int blockers = 0;
    int relocate = 0;
    int transport = 0;
    int wait = 0;
    int eta = 0;
    int nearestTime = 0;
    int nearestBin = 0;
    int nearestRobot = -1;
    int nearestBlockers = 0;
};

struct Job
{
    int bin;
    int arrival;
    bool prep;
    int product;
    int owner = -1;
    int source = -1;
    int delivered = -1;
    int done = -1;
    Decision decision;
    int finish = 0;
    int destination = -1;
    int level = 0;

    bool inbound() const
    {
        return destination >= 0;
    }

    int stackCell() const
    {
        return inbound() ? destination : source;
    }

    std::map<int, int> slots;
};

struct Plan
{
    int start = 0;
    std::deque<Step> path;
    std::map<int, int> slots;
    Decision cost;
};

struct Robot
{
    struct Activity
    {
        int travel = 0;
        int handling = 0;
        int service = 0;
        int waiting = 0;

        int active() const
        {
            return travel + handling + service;
        }
    };

    int cell;
    int home;
    int cargo = 0;
    int job = -1;
    Plan plan;
    std::string reason;
    Activity activity;

    int positionAfter(int ticks) const
    {
        if (ticks == 0)
        {
            return cell;
        }
        return ticks <= int(plan.path.size()) ? plan.path[ticks - 1].cell : home;
    }
};

bool collision(int from, int to, int otherFrom, int otherTo);
// Rebuild the route for the ordered operations in plan, including return.
bool spaceTimeRoute(Plan& plan,
                    const World& world,
                    const std::vector<Robot>& bots,
                    int robot,
                    int start,
                    bool preparation = false);
class Pool;

struct Engine
{
    World world;
    std::vector<Robot> bots;
    std::vector<Job> jobs;
    int tick = 0;
    int shifts = 0;
    int served = 0;
    int conflicts = 0;
    bool avoidConflicts = true;
    bool automatic = false;

    int popularProduct() const
    {
        return 1 + (tick / 200) % 8;
    }

    std::set<int> reserved, incoming;
    explicit Engine(World initial = {}, int count = 2, int workers = 2);
    int available(int product) const;
    bool locked(int cell) const;
    int freeSlots(int cell) const;
    int nextLevel(int cell) const;
    int receivingBin() const;
    bool receivingActive(int robot) const;
    bool skipReceiving(int robot);
    int receive(int product, int cell, int level);
    std::vector<int> receiveRandom(int count);
    bool order(int product, bool prep = false);
    void advance();
    bool idle() const;

private:
    void generateWork();
    int nextEvent = 0;
    std::mt19937 demand{8128};
    void commit(Job job, Plan plan);
    std::shared_ptr<Pool> pool;
    int nextBin = 1;
    std::mt19937 deliveryRandom{2026};
};
} // namespace shift
