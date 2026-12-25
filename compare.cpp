#include "sim.hpp"
#include <array>
#include <iostream>
#include <iomanip>
using namespace shift;

// Weekly totals before December. Christmas lighting gets a seasonal boost.
static int forecast()
{
    std::array<int, 3> history{12, 19, 8};
    history[0] *= 2;
    return 1 + int(std::max_element(history.begin(), history.end()) - history.begin());
}

int main()
{
    constexpr int peak = 100;
    const World layout;
    std::cout << "case       strategy     mean   max   moves(pre)  last delivery from peak\n";
    for (bool hit : {true, false})
    {
        const std::array<int, 5> demand{hit ? 1 : 2, 7, hit ? 1 : 2, 5, hit ? 1 : 2};
        for (bool prep : {false, true})
        {
            Engine e(layout);
            if (prep)
            {
                e.order(forecast(), true);
            }
            int before = 0;
            for (int t = 0; t < 2000; ++t)
            {
                if (t == peak)
                {
                    before = e.shifts;
                }
                for (int i = 0; i < int(demand.size()); ++i)
                {
                    if (t == peak + i * 18)
                    {
                        e.order(demand[i]);
                    }
                }
                e.advance();
                if (e.served == demand.size() && e.idle())
                {
                    break;
                }
            }
            if (!e.idle() || e.served != demand.size())
            {
                return 1;
            }
            int total = 0, worst = 0, last = 0;
            for (auto& j : e.jobs)
            {
                if (!j.prep)
                {
                    int time = j.delivered - j.arrival;
                    total += time;
                    worst = std::max(worst, time);
                    last = std::max(last, j.delivered);
                }
            }
            std::cout << (hit ? "hit        " : "miss       ")
                      << (prep ? "forecast  " : "reactive  ") << std::fixed << std::setprecision(1)
                      << std::setw(7) << double(total) / demand.size() << std::setw(6) << worst
                      << std::setw(7) << e.shifts << " (" << before << ")" << std::setw(12)
                      << last - peak << "\n";
        }
    }
}
