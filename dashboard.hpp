#pragma once
#include "analytics.hpp"
#include <future>
#include <fstream>
#include <optional>
#include <filesystem>
#include <chrono>

namespace
{
string decimal(double value)
{
    return TextFormat("%.1f", value);
}

struct Dashboard
{
    bool open = false, compare = false;
    int count = 25, interval = 8, horizon = 600;
    std::future<Report> task;
    std::optional<Report> result;
    string notice;
    const Color colors[3] = {cyan, gold, mint};
    const string titles[3] = {"1 robot", "2 bez optymalizacji", "2 z optymalizacją"};

    void chart(
        const std::vector<const Metrics*>& series, int end, int maximum, float top, float height)
    {
        float left = 98, right = 1358;
        for (int i = 0; i <= 4; ++i)
        {
            float y = top + height * (1 - i / 4.f);
            DrawLineEx({left, y}, {right, y}, 1, slate);
            label(to_string(i * maximum / 4), 51, y - 10, 16, muted);
            label(to_string(i * end / 4), left + (right - left) * i / 4 - 10, top + height + 9, 16,
                  muted);
        }
        for (int i = 0; i < int(series.size()); ++i)
        {
            auto& m = *series[i];
            Color color = series.size() == 1 ? mint : colors[i];
            Vector2 point{left, top + height};
            int total = 0;
            for (int t : m.deliveryTimes)
            {
                if (t > end)
                {
                    break;
                }
                float x = left + (right - left) * t / end;
                Vector2 next{x, top + height - height * (++total) / maximum};
                DrawLineEx(point, {x, point.y}, 3, color);
                DrawLineEx({x, point.y}, next, 3, color);
                point = next;
            }
            float x = left + (right - left) * std::min(end, m.ticks) / end;
            DrawLineEx(point, {x, point.y}, 3, color);
            DrawCircleV({x, point.y}, 5, color);
        }
    }

    void live(const Engine& e)
    {
        auto m = measure(e);
        const string keys[] = {"Wydano", "Przyjęto", "Średni czas wydania", "Przełożenia",
                               "Wykorzystanie"};
        string values[] = {to_string(m.issued), to_string(m.received),
                           m.issued ? decimal(m.mean) + " kroków" : "–", to_string(m.relocations),
                           decimal(m.utilization) + "%"};
        for (int i = 0; i < 5; ++i)
        {
            float x = 32 + 278 * i;
            rect(x, 126, 264, 111, panel);
            label(keys[i], x + 19, 141, 19, muted);
            label(values[i], x + 19, 175, 32, i == 0 ? mint : ink, true);
        }
        rect(32, 255, 1376, 286, panel);
        label("Wydane zamówienia", 55, 270, 24, ink, true);
        label("Narastająco  /  krok symulacji", 1105, 276, 18, muted);
        chart({&m}, std::max(4, ((m.ticks + 3) / 4) * 4), std::max(4, ((m.issued + 3) / 4) * 4),
              322, 170);
        rect(32, 559, 1376, 305, panel);
        label("Czas pracy robotów", 55, 576, 24, ink, true);
        label("Dystans: " + to_string(m.distance) + " pól     Plany A*: " + to_string(m.reroutes),
              1005, 580, 19, muted);
        const Color palette[] = {mint, cyan, violet, gold, slate};
        const string types[] = {"Jazda", "Chwytak", "Wydanie", "Oczekiwanie", "Bezczynność"};
        for (int k = 0; k < 5; ++k)
        {
            float x = 223 + 231 * k;
            DrawCircleV({x, 635}, 6, palette[k]);
            label(types[k], x + 15, 623, 18, muted);
        }
        for (int i = 0; i < int(e.bots.size()); ++i)
        {
            auto a = e.bots[i].activity;
            int times[] = {a.travel, a.handling, a.service, a.waiting,
                           e.tick - a.active() - a.waiting};
            float y = 666 + i * 74;
            label("R" + to_string(i + 1), 56, y, 25, tint(i), true);
            label(decimal(100. * a.active() / std::max(1, e.tick)) + "%", 104, y + 3, 19, ink,
                  true);
            float pos = 217;
            rect(pos, y, 1155, 13, bg);
            for (int k = 0; k < 5; ++k)
            {
                float width = 1155.f * times[k] / std::max(1, e.tick);
                if (width > 0)
                {
                    DrawRectangleRec({pos, y, width, 13}, palette[k]);
                }
                pos += width;
                label(to_string(times[k]), 219 + 231 * k, y + 20, 19, ink, true);
            }
        }
        label("Wykorzystanie obejmuje jazdę, chwytak i wydanie. Średni czas liczymy od zamówienia "
              "do wydania, bez dostaw.",
              55, 824, 18, muted);
    }

    void experiment(const Engine& e, unsigned seed)
    {
        if (task.valid() && task.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        {
            try
            {
                result = task.get();
            }
            catch (const std::exception& ex)
            {
                notice = ex.what();
            }
            if (result &&
                (result->config.seed != seed || result->config.width != e.world.w ||
                 result->config.height != e.world.h || result->config.depth != e.world.depth))
            {
                result.reset();
            }
        }
        rect(32, 119, 1376, 100, panel);
        auto cycle = [&](string title, int& value, int a, int b, int c, float x)
        {
            label(title, x, 129, 17, muted);
            if (button(to_string(value), x, 158, 144, 43) && !task.valid())
            {
                value = value == a ? b : value == b ? c : a;
                result.reset();
                notice.clear();
            }
        };
        label("Plansza startowa", 56, 129, 17, muted);
        label("Seed " + to_string(seed), 56, 164, 22, ink, true);
        cycle("Zamówienia", count, 10, 25, 50, 300);
        cycle("Co ile kroków", interval, 4, 8, 12, 484);
        cycle("Pomiar w kroku", horizon, 600, 1200, 2400, 668);
        if (button(task.valid() ? "Obliczanie..." : "Uruchom test", 852, 148, 242, 53, true) &&
            !task.valid())
        {
            result.reset();
            notice.clear();
            task = std::async(
                std::launch::async, benchmark,
                Experiment{seed, e.world.w, e.world.h, e.world.depth, count, interval, horizon});
        }
        if (result && button("Eksport CSV", 1114, 148, 265, 53))
        {
            auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
            auto path = std::filesystem::path(GetApplicationDirectory()) /
                        ("StackShift-" + to_string(stamp) + ".csv");
            std::ofstream out(path);
            exportCsv(out, *result);
            out.close();
            notice = out ? "Zapisano obok programu: " + path.filename().string()
                         : "Nie udało się zapisać CSV.";
        }
        if (!result)
        {
            label(task.valid() ? "Trwa porównanie trzech trybów..."
                               : "Porównaj trzy strategie na tej samej planszy",
                  65, 310, 32, ink, true);
            label("Klikaj liczby, aby zmienić parametry. Każdy tryb otrzyma te same produkty w "
                  "tych samych krokach.",
                  65, 378, 22, muted);
            label("Test korzysta z osobnych symulacji bez dostaw. Wyniki nie zmienią bieżącego "
                  "magazynu.",
                  65, 418, 22, muted);
            label(notice, 65, 475, 20, gold);
            return;
        }
        rect(32, 236, 1376, 306, panel);
        label("Wydania w czasie", 55, 250, 23, ink, true);
        std::vector<const Metrics*> lines;
        for (int i = 0; i < 3; ++i)
        {
            auto& m = result->rows[i];
            lines.push_back(&m);
            int issued =
                int(std::upper_bound(m.deliveryTimes.begin(), m.deliveryTimes.end(), horizon) -
                    m.deliveryTimes.begin());
            label(titles[i] + "   " + to_string(issued) + " / " + to_string(count), 480 + i * 305,
                  254, 19, colors[i], true);
        }
        chart(lines, horizon, ((count + 3) / 4) * 4, 303, 192);
        rect(32, 558, 1376, 253, panel);
        label("Pełny przebieg", 55, 569, 22, ink, true);
        label("Czasy w krokach   /   dystans w polach", 1025, 572, 17, muted);
        const string headers[] = {"Średni czas", "Maksimum",    "Ostatnie wydanie", "Dystans",
                                  "Postoje",     "Przełożenia", "Wykorzystanie"};
        const float xs[] = {345, 490, 630, 836, 960, 1082, 1250};
        for (int k = 0; k < 7; ++k)
        {
            label(headers[k], xs[k], 610, 18, muted);
        }
        for (int i = 0; i < 3; ++i)
        {
            auto& m = result->rows[i];
            float y = 648 + i * 50;
            label(titles[i], 55, y, 20, colors[i], true);
            string cells[] = {decimal(m.mean),
                              to_string(m.longest),
                              to_string(m.latest),
                              to_string(m.distance),
                              to_string(m.waiting),
                              to_string(m.relocations),
                              decimal(m.utilization) + "%"};
            for (int k = 0; k < 7; ++k)
            {
                label(cells[k], xs[k], y, 21, ink, true);
            }
        }
        double delta = 100.0 * (result->rows[2].mean / result->rows[1].mean - 1);
        label("Zmiana średniego czasu po włączeniu optymalizacji dla dwóch robotów", 40, 825, 19,
              ink);
        label((delta > 0 ? "+" : string()) + decimal(delta) + "%", 685, 822, 23,
              delta <= 0 ? mint : gold, true);
        label(notice.empty() ? "Wykres pokazuje wydania do wybranego kroku. Tabela obejmuje "
                               "wszystkie zlecenia aż do powrotu robotów do baz."
                             : notice,
              40, 858, 17, muted);
    }

    void draw(Engine& e, unsigned seed, bool& paused)
    {
        DrawRectangle(0, 0, W, 94, panel);
        label("Analityka", 32, 24, 34, ink, true);
        if (button("Statystyki", 250, 23, 160, 48, !compare))
        {
            compare = false;
        }
        if (button("Porównanie", 423, 23, 178, 48, compare))
        {
            compare = true;
        }
        label("Krok " + to_string(e.tick), 755, 34, 20, muted, true);
        if (button(paused ? "Wznów" : "Pauza", 956, 23, 143, 48) || IsKeyPressed(KEY_SPACE))
        {
            paused = !paused;
        }
        if (button("Wróć do magazynu", 1114, 23, 293, 48))
        {
            open = false;
        }
        if (compare)
        {
            experiment(e, seed);
        }
        else
        {
            live(e);
        }
    }
};
} // namespace
