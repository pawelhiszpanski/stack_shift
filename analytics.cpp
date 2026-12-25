#include "analytics.hpp"

namespace shift
{
Metrics measure(const Engine& e)
{
    Metrics m;
    m.ticks = e.tick;
    m.relocations = e.shifts;
    for (auto& bot : e.bots)
    {
        m.distance += bot.activity.travel;
        m.waiting += bot.activity.waiting;
        m.utilization += bot.activity.active();
    }
    if (e.tick)
    {
        m.utilization *= 100.0 / e.tick / e.bots.size();
    }
    for (auto& job : e.jobs)
    {
        if (job.decision.rerouted)
        {
            ++m.reroutes;
        }
        if (job.delivered < 0 || job.prep)
        {
            continue;
        }
        if (job.inbound())
        {
            ++m.received;
            continue;
        }
        ++m.issued;
        int latency = job.delivered - job.arrival;
        m.mean += latency;
        m.longest = std::max(m.longest, latency);
        m.latest = std::max(m.latest, job.delivered);
        m.deliveryTimes.push_back(job.delivered);
    }
    if (m.issued)
    {
        m.mean /= m.issued;
    }
    std::sort(m.deliveryTimes.begin(), m.deliveryTimes.end());
    return m;
}

Report benchmark(Experiment config)
{
    World initial(config.width, config.height, config.depth, config.seed);
    Report result{config};
    if (config.orders < 1 || config.orders > int(initial.contents.size()) || config.interval < 1 ||
        config.horizon < 1 || 1LL * (config.orders - 1) * config.interval >= config.horizon)
    {
        throw std::invalid_argument("Nieprawidłowe parametry eksperymentu");
    }
    // Sample without replacement so all three runs can fulfill the same requests.
    for (auto [id, sku] : initial.contents)
    {
        result.demand.push_back(sku);
    }
    std::mt19937 rng(config.seed);
    for (size_t n = result.demand.size(); n > 1; --n)
    {
        std::swap(result.demand[n - 1], result.demand[rng() % n]);
    }
    result.demand.resize(config.orders);
    for (int mode = 0; mode < 3; ++mode)
    {
        Engine run(initial, mode == 0 ? 1 : 2);
        run.avoidConflicts = mode != 1;
        for (int sku : result.demand)
        {
            int arrival = int(run.jobs.size()) * config.interval;
            while (run.tick < arrival)
            {
                run.advance();
            }
            if (!run.order(sku))
            {
                throw std::runtime_error("Nie udało się przydzielić zamówienia");
            }
        }
        while (!run.idle())
        {
            run.advance();
        }
        result.rows[mode] = measure(run);
    }
    return result;
}

void exportCsv(std::ostream& out, const Report& report)
{
    auto& c = report.config;
    out << "seed,width,height,depth,orders,interval,horizon,mode,issued_by_horizon,mean_latency,"
           "max_latency,last_issue,finish,distance,waiting,relocations,utilization_percent,astar_"
           "plans\n";
    const char* modes[] = {"single", "dual_fixed", "dual_optimized"};
    for (int i = 0; i < 3; ++i)
    {
        auto& m = report.rows[i];
        auto issued = std::upper_bound(m.deliveryTimes.begin(), m.deliveryTimes.end(), c.horizon) -
                      m.deliveryTimes.begin();
        out << c.seed << ',' << c.width << ',' << c.height << ',' << c.depth << ',' << c.orders
            << ',' << c.interval << ',' << c.horizon << ',' << modes[i] << ',' << issued << ','
            << m.mean << ',' << m.longest << ',' << m.latest << ',' << m.ticks << ',' << m.distance
            << ',' << m.waiting << ',' << m.relocations << ',' << m.utilization << ',' << m.reroutes
            << '\n';
    }
}
} // namespace shift
