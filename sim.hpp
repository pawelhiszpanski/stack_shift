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
namespace shift {
enum Action { Move, Lift, Drop, Serve, Wait, Pickup };
struct Step {
    int cell;
    Action action;
    int bin=0, left=1, job=-1;
};
struct World {
    int w,h,depth;
    std::vector<std::vector<int>> stacks;
    // Stable bin ID -> product ID until dispatch at the station.
    std::map<int,int> contents;
    int station() const { return (h+1)*w+w/2; }
    int receiving() const { return (h+1)*w; }
    int source(int bin) const;
    std::string label(int cell) const;
    World(int x=5,int y=5,int d=4,unsigned seed=0);
};
struct Decision {
    bool rerouted=false;
    int extraMoves=0,routeWait=0,returnDelay=0;
    int copies=0,pairs=0,drive=0,blockers=0,relocate=0,transport=0,wait=0;
    int eta=0,nearestTime=0,nearestBin=0,nearestRobot=-1;
    int nearestBlockers=0;
};
struct Job {
    int bin, arrival;
    bool prep;
    int product;
    int owner=-1, source=-1, delivered=-1, done=-1;
    Decision decision;
    int finish=0;
    int destination=-1,level=0;
    bool inbound() const { return destination>=0; }
    int stackCell() const { return inbound()?destination:source; }
    std::map<int,int> slots;
};
struct Plan {
    int start=0;
    std::deque<Step> path;
    std::map<int,int> slots;
    Decision cost;
};
struct Robot {
    int cell, home;
    int cargo=0, job=-1;
    Plan plan;
    std::string reason;
};
bool collision(int from,int to,int otherFrom,int otherTo);
// Rebuild the route for the ordered operations in plan, including return.
bool spaceTimeRoute(Plan& plan,const World& world,const std::vector<Robot>& bots,
                    int robot,int start,bool preparation=false);
class Pool;
struct Engine {
    World world;
    std::vector<Robot> bots;
    std::vector<Job> jobs;
    int tick=0, shifts=0, served=0, conflicts=0;
    bool avoidConflicts=true;
    bool automatic=false;
    int popularProduct() const { return 1+(tick/200)%8; }
    std::set<int> reserved,incoming;
    explicit Engine(World initial={},int count=2,int workers=2);
    int available(int product) const;
    bool locked(int cell) const;
    int freeSlots(int cell) const;
    int nextLevel(int cell) const;
    int receivingBin() const;
    bool receivingActive(int robot) const;
    bool skipReceiving(int robot);
    int receive(int product,int cell,int level);
    std::vector<int> receiveRandom(int count);
    bool order(int product,bool prep=false);
    void advance();
    bool idle() const;
private:
    void generateWork();
    int nextEvent=0;
    std::mt19937 demand{8128};
    void commit(Job job,Plan plan);
    std::shared_ptr<Pool> pool;
    int nextBin=1;
    std::mt19937 deliveryRandom{2026};
};
}
