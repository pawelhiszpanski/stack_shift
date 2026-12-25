#include "sim.hpp"
#include <raylib.h>
#include <raymath.h>
#include <array>
#include <cmath>
#include <iostream>
#include <map>

using namespace shift;
using std::string;
using std::to_string;

namespace
{
constexpr Color bg{14, 22, 34, 255};
constexpr Color panel{23, 35, 51, 255};
constexpr Color muted{159, 181, 203, 255};
constexpr Color ink{239, 246, 255, 255};
constexpr Color mint{72, 231, 191, 255};
constexpr Color gold{255, 185, 76, 255};
constexpr Color violet{182, 151, 255, 255};
constexpr Color slate{46, 65, 87, 255};
constexpr Color pink{255, 83, 151, 255};
constexpr int W = 1440, H = 900;
constexpr Color cyan{79, 203, 255, 255};
Font normal, bold;
Vector2 mouse;
bool click;
const string names[] = {"",      "Lampki LED", "Termos", "Słuchawki", "Kamera",
                        "Zegar", "Głośnik",    "Mysz",   "Latarka"};

string name(int id)
{
    return names[id];
}

Color tint(int i)
{
    return i ? violet : mint;
}

void rect(float x, float y, float w, float h, Color c)
{
    DrawRectangleRounded({x, y, w, h}, std::min(1.f, 16 / std::min(w, h)), 6, c);
}

void label(string s, float x, float y, float size = 20, Color c = ink, bool heavy = false)
{
    DrawTextEx(heavy ? bold : normal, s.c_str(), {x, y}, size, 0.5f, c);
}

bool button(string s, float x, float y, float w, float h, bool active = false)
{
    bool over = CheckCollisionPointRec(mouse, {x, y, w, h});
    rect(x, y, w, h, active ? mint : over ? Color{60, 84, 108, 255} : slate);
    float size = 19;
    auto width = MeasureTextEx(bold, s.c_str(), size, 0.5f).x;
    label(s, x + (w - width) / 2, y + (h - size) / 2 - 1, size, active ? bg : ink, true);
    return over && click;
}

Font font(const char* path)
{
    std::vector<int> chars;
    for (int i = 32; i < 384; ++i)
    {
        chars.push_back(i);
    }
    chars.push_back(0x2013);
    auto f = LoadFontEx(path, 48, chars.data(), int(chars.size()));
    SetTextureFilter(f.texture, TEXTURE_FILTER_BILINEAR);
    return f;
}

void box(Vector3 p, float w, float h, float d, Color c)
{
    DrawCube(p, w, h, d, c);
    DrawCube({p.x - w * .5f - .001f, p.y, p.z}, .002f, h, d, ColorBrightness(c, -.3f));
    DrawCube({p.x + w * .5f + .001f, p.y, p.z}, .002f, h, d, ColorBrightness(c, -.28f));
    DrawCube({p.x, p.y + h * .5f + .001f, p.z}, w, .002f, d, ColorBrightness(c, .16f));
}

Vector3 at(const World& w, int c, float y = 0)
{
    return {float(c % w.w) - (w.w - 1) * .5f, y, float(c / w.w) - (w.h + 1) * .5f};
}

Vector3 up(Vector3 p, float h)
{
    p.y += h;
    return p;
}

void rim(Vector3 p, Color color, float width = .045f)
{
    for (float a : {-.47f, .47f})
    {
        DrawCube({p.x + a, p.y, p.z}, width, .04f, 1, color);
        DrawCube({p.x, p.y, p.z + a}, 1, .04f, width, color);
    }
}

void binBox(Vector3 p, int sku, bool ordered, bool chosen)
{
    Color color = ordered  ? pink
                  : chosen ? gold
                           : Color{64, (unsigned char)(102 + sku % 4 * 10), 154, 255};
    box(p, .83f, .265f, .83f, color);
    DrawCube(up(p, .115f), .88f, .045f, .88f, ColorBrightness(color, .19f));
    DrawCube(up(p, .14f), .65f, .012f, .65f, ColorBrightness(color, -.13f));
    DrawCube({p.x, p.y, p.z + .42f}, .23f, .082f, .015f, ink);
}

string state(const Robot& b, const World& w)
{
    if (!b.reason.empty())
    {
        return b.reason;
    }
    if (b.job < 0)
    {
        return b.cell == b.home ? "Gotowy" : "Przejście do kolejnego zadania";
    }
    auto s = b.plan.path.front();
    if (s.action == Pickup)
    {
        return "Odbiera dostawę";
    }
    if (s.action == Lift)
    {
        return "Podnosi / " + name(w.contents.at(s.bin));
    }
    if (s.action == Drop)
    {
        return "Odkłada / " + name(w.contents.at(s.bin)) + " / " + w.label(s.cell);
    }
    if (s.action == Serve)
    {
        return "Obsługuje wydanie";
    }
    return b.cargo ? "Wiezie / " + name(w.contents.at(b.cargo)) : "Przejazd";
}

} // namespace

#include "dashboard.hpp"

namespace
{
struct Demo
{
    Dashboard stats;
    Engine e;
    int mode = 1, product = 1, selected = 11, speed = 1;
    int focus = -1;
    int pickLevel = 0;
    unsigned seed = 0;
    bool editingSeed = false;
    string seedText = "0";
    bool explain = false, catalog = false, dragging = false;
    bool delivery = false;
    string deliveryNote;
    float noteTime = 0;
    int first = 0;
    float slide = 0, grab = 0, scrollRemainder = 0;
    bool paused = true;

    bool ordered(int id) const
    {
        return e.reserved.contains(id);
    }

    void drawBin(Vector3 pos, int id) const
    {
        int sku = e.world.contents.at(id);
        binBox(pos, sku, ordered(id), sku == product);
    }

    float angle = .67f, zoom = 1, phase = 0;

    void reset(int m, int width = 5, int height = 5, int depth = 4)
    {
        stats.result.reset();
        stats.notice.clear();
        mode = m;
        e = Engine(World(width, height, depth, seed), m == 0 ? 1 : 2);
        pickLevel = 0;
        editingSeed = false;
        seedText = to_string(seed);
        e.avoidConflicts = m != 2;
        focus = -1;
        explain = false;
        delivery = false;
        noteTime = 0;
        first = 0;
        catalog = false;
        slide = 0;
        dragging = false;
        scrollRemainder = 0;
        product = 1;
        selected = 2 * e.world.w + 1;
        paused = true;
        phase = 0;
        zoom = 1;
    }

    void scene(float scale)
    {
        auto& w = e.world;
        float height = .32f * w.depth;
        float span = std::max(w.w, w.h + 1) * 1.45f + height * .52f;
        float s = std::sin(angle), c = std::cos(angle);
        Vector3 target = {c * span * zoom * .223f, -height * .42f, -s * span * zoom * .223f};
        Camera3D cam{Vector3Add(target, {s * 48, 42, c * 48}),
                     target,
                     {0, 1, 0},
                     span * zoom,
                     CAMERA_ORTHOGRAPHIC};
        auto project = [&](Vector3 p)
        {
            return GetWorldToScreenEx(p, cam, W, H);
        };
        bool inside =
            mouse.x < 1028 && mouse.y > 94 && mouse.y < 742 && !(mouse.x > 775 && mouse.y < 258);
        if (inside)
        {
            if (IsMouseButtonDown(MOUSE_RIGHT_BUTTON))
            {
                angle += GetMouseDelta().x * .007f / scale;
            }
            zoom = std::clamp(zoom - GetMouseWheelMove() * .08f, .65f, 1.35f);
        }
        // Invert the projected rail plane to pick the cell even over empty stacks.
        auto o = project(at(w, 0)), a = Vector2Subtract(project(at(w, 1)), o),
             b = Vector2Subtract(project(at(w, w.w)), o), d = Vector2Subtract(mouse, o);
        float det = a.x * b.y - a.y * b.x;
        int x = int(std::round((d.x * b.y - d.y * b.x) / det)),
            z = int(std::round((a.x * d.y - a.y * d.x) / det));
        int hover = inside && x >= 0 && x < w.w && z >= 1 && z <= w.h ? z * w.w + x : -1;
        if (click && hover >= 0)
        {
            selected = hover;
            explain = false;
            catalog = delivery;
            noteTime = 0;
            pickLevel = 0;
        }
        BeginMode3D(cam);
        box({0, -height - .1f, 0}, w.w + .24f, .2f, w.h + .24f, slate);
        auto progress = [&](Step step)
        {
            return (3 - step.left + (paused ? 0 : phase)) / 3;
        };
        for (int i = w.w; i < w.w * (w.h + 1); ++i)
        {
            int k = 0;
            for (int id : w.stacks[i])
            {
                float y = -height + .16f + .32f * k++;
                if (id == w.stacks[i].back())
                {
                    for (auto& bot : e.bots)
                    {
                        if (bot.cell != i || bot.plan.path.empty())
                        {
                            continue;
                        }
                        auto step = bot.plan.path.front();
                        if (step.action == Lift)
                        {
                            y += (.30f - y) * std::max(0.f, 2 * progress(step) - 1);
                        }
                    }
                }
                drawBin(at(w, i, y), id);
            }
        }
        for (int i = 0; i <= w.w; ++i)
        {
            DrawCube({i - w.w * .5f, 0, 0}, .045f, .07f, float(w.h), muted);
        }
        for (int i = 0; i <= w.h; ++i)
        {
            DrawCube({0, 0, i - w.h * .5f}, float(w.w), .07f, .045f, muted);
        }
        for (int i = 0; i <= w.w; ++i)
        {
            for (float side : {-.5f, .5f})
            {
                DrawCube({i - w.w * .5f, -height * .5f, side * w.h}, .045f, height, .045f, slate);
            }
        }
        auto port = at(w, w.station());
        box(up(port, -height * .5f), 1, height, 1, Color{191, 106, 38, 255});
        rim(port, gold, .09f);
        for (int i = -2; i <= 2; ++i)
        {
            DrawCube({port.x, .01f, port.z + i * .16f}, .76f, .04f, .08f, gold);
        }
        auto dock = at(w, w.receiving());
        box(up(dock, -height * .5f), 1, height, 1, Color{30, 114, 165, 255});
        rim(dock, cyan, .09f);
        for (int i = -2; i <= 2; ++i)
        {
            DrawCube({dock.x, .01f, dock.z + i * .16f}, .76f, .04f, .08f, cyan);
        }
        if (int id = e.receivingBin())
        {
            float y = .17f;
            for (auto& bot : e.bots)
            {
                if (!bot.plan.path.empty())
                {
                    auto s = bot.plan.path.front();
                    if (s.action == Pickup && s.bin == id)
                    {
                        y += .13f * progress(s);
                    }
                }
            }
            drawBin(up(dock, y), id);
        }
        rim(at(w, selected, .08f), gold, .08f);
        if (hover >= 0)
        {
            rim(at(w, hover, .12f), ink);
        }
        std::vector<Vector3> robots;
        for (int i = 0; i < int(e.bots.size()); ++i)
        {
            auto& bot = e.bots[i];
            auto col = tint(i);
            box(at(w, bot.home, -.08f), 1, .14f, 1, slate);
            rim(at(w, bot.home), col);
            if (bot.job >= 0)
            {
                int src = e.jobs[bot.job].stackCell();
                if (src >= 0)
                {
                    rim(at(w, src, .16f), col, .075f);
                }
            }
            auto p = at(w, bot.cell, .08f);
            float lift = .22f;
            if (!bot.plan.path.empty())
            {
                auto next = bot.plan.path.front();
                float t = paused ? 0 : phase;
                if (next.action == Move)
                {
                    p = Vector3Lerp(p, at(w, next.cell, .08f), t);
                }
                if (next.action == Lift || next.action == Drop)
                {
                    float u = progress(next);
                    float low = -height - .08f + .32f * w.stacks[bot.cell].size() +
                                (next.action == Lift ? -.16f : .16f);
                    float grip = .22f + (low - .22f) * (1 - std::abs(2 * u - 1));
                    if (next.action == Drop)
                    {
                        lift = .22f + (low - .22f) * std::min(1.f, 2 * u);
                    }
                    DrawLine3D(up(p, .5f), up(p, grip), ink);
                    DrawCube(up(p, grip + .15f), .65f, .05f, .65f, col);
                }
            }
            robots.push_back(p);
            if (bot.cargo)
            {
                drawBin(up(p, lift), bot.cargo);
            }
            for (float edge : {-.38f, .38f})
            {
                box({p.x + edge, p.y + .27f, p.z}, .115f, .52f, .8f, col);
                for (float end : {-.29f, .29f})
                {
                    DrawCube({p.x + edge, p.y, p.z + end}, .16f, .16f, .18f, bg);
                }
            }
            box(up(p, .53f), .9f, .22f, .88f, col);
            box(up(p, .67f), .54f, .08f, .45f, panel);
            Color indicator = bot.cargo ? gold : ink;
            if (e.incoming.contains(bot.cargo))
            {
                indicator = cyan;
            }
            else if (ordered(bot.cargo))
            {
                indicator = pink;
            }
            DrawCube(up(p, .72f), .26f, .035f, .09f, indicator);
        }
        EndMode3D();
        auto tag = [&](Vector3 p, string text, Color color)
        {
            auto v = project(p);
            float width = MeasureTextEx(bold, text.c_str(), 17, .5f).x + 18;
            rect(v.x - width / 2, v.y - 14, width, 27, color);
            label(text, v.x - width / 2 + 9, v.y - 10, 17, bg, true);
        };
        tag(up(port, -.39f), "WYDANIE", gold);
        tag(up(dock, -.48f), "PRZYJĘCIE", cyan);
        // Keep a marker visible even when the requested bin is buried.
        auto marker = [&](Vector3 p)
        {
            auto v = project(p);
            DrawCircleV(v, 10, bg);
            DrawCircleV(v, 8, pink);
            DrawCircleV(v, 3, bg);
        };
        for (int id : e.reserved)
        {
            int src = w.source(id);
            if (src >= 0)
            {
                marker(at(w, src, .10f));
            }
        }
        for (int i = 0; i < int(robots.size()); ++i)
        {
            if (ordered(e.bots[i].cargo))
            {
                marker(up(robots[i], .75f));
            }
        }
        for (int i = 0; i < int(robots.size()); ++i)
        {
            tag(up(robots[i], 1.02f), "R" + to_string(i + 1), tint(i));
        }
        if (hover >= 0)
        {
            tag(at(w, hover, .48f), w.label(hover), ink);
        }
    }

    void decisionPanel()
    {
        const auto& j = e.jobs.at(focus);
        const auto& d = j.decision;
        auto robot = "R" + to_string(j.owner + 1);
        string routing = "Trasa bez konfliktu";
        if (mode == 2)
        {
            routing = "Stała trasa";
        }
        else if (d.rerouted)
        {
            routing = "A*   Objazd: +" + to_string(d.extraMoves) +
                      " pól     Postój: " + to_string(d.routeWait) + " kroków";
        }
        if (j.inbound())
        {
            label("Dostawa #" + to_string(focus + 1), 1052, 638, 21, cyan, true);
            label(robot + "   /   " + name(j.product) + "   #" + to_string(j.bin), 1052, 674, 20,
                  tint(j.owner), true);
            label("Przyjęcie do " + e.world.label(j.destination) + "   /   poziom " +
                      to_string(j.level),
                  1052, 696, 18);
            label(routing, 1052, 716, 17, cyan);
            label("Dojazd   " + to_string(d.drive) + "      Czekanie   " + to_string(d.wait), 1052,
                  739, 18);
            label("Odbiór   3     Przewóz   " + to_string(d.transport) + "     Odłożenie   3", 1052,
                  769, 18);
            label("Czas przyjęcia   " + to_string(d.eta) + " kroków", 1052, 804, 21, cyan, true);
            label(j.delivered < 0 ? "Dostępny po odłożeniu na stos."
                                  : "Przyjęto w kroku " + to_string(j.delivered),
                  1052, 839, 17, muted);
            return;
        }
        label("Plan #" + to_string(focus + 1) + "   /   " + name(j.product), 1052, 638, 21, ink,
              true);
        label(robot + "    " + e.world.label(j.source) + "    pojemnik #" + to_string(j.bin), 1052,
              667, 19, tint(j.owner), true);
        label(mode == 2 ? "Wybrano najniższy dostępny numer."
                        : "Dostępne sztuki   " + to_string(d.copies) + "     Sprawdzone pary   " +
                              to_string(d.pairs),
              1052, 688, 17, muted);
        label(routing, 1052, 707, 17, cyan);
        label("Dojazd   " + to_string(d.drive) + "      Czekanie   " + to_string(d.wait), 1052, 728,
              18);
        label("Przełożenia (" + to_string(d.blockers) + ")   " + to_string(d.relocate) +
                  "      Transport   " + to_string(d.transport),
              1052, 749, 18);
        label("Pobranie   3      Obsługa   5", 1052, 773, 18);
        label("Czas realizacji   " + to_string(d.eta) + " kroków", 1052, 799, 22, mint, true);
        int saved = d.nearestTime - d.eta;
        if (mode == 2)
        {
            label("R1 i R2 dostają zlecenia na zmianę.", 1052, 837, 17, muted);
        }
        else if (saved > 0)
        {
            label("R" + to_string(d.nearestRobot + 1) + " / #" + to_string(d.nearestBin) +
                      " najbliżej   " + to_string(d.nearestTime) + " kroków, przeszkód " +
                      to_string(d.nearestBlockers),
                  1052, 828, 16, muted);
            label("Oszczędność   " + to_string(saved) + " kroków", 1052, 848, 17, gold, true);
        }
        else
        {
            label("Najkrótszy dojazd daje taki sam czas.", 1052, 836, 17, muted);
        }
    }

    void deliverySummary()
    {
        auto& w = e.world;
        int free = 0;
        for (int c = w.w; c < w.w * (w.h + 1); ++c)
        {
            free += e.freeSlots(c);
        }
        rect(1030, 446, 386, 166, panel);
        label("Dostawa do stosu " + w.label(selected), 1052, 457, 22, ink, true);
        label("Wskaż stos na mapie i kliknij zielone pole", 1052, 491, 17, muted);
        label("w przekroju poniżej. Wolne miejsca: " + to_string(free), 1052, 514, 17, muted);
        string info = "Dodaj produkt: " + name(product);
        if (e.locked(selected) && !e.freeSlots(selected))
        {
            info = "Brak wolnych miejsc na dostawę";
        }
        else if (!e.freeSlots(selected))
        {
            info = "Stos pełny. Wybierz inny.";
        }
        label(info, 1052, 544, 18, e.freeSlots(selected) ? mint : gold, true);
        if (noteTime > 0)
        {
            label(deliveryNote, 1052, 575, 17, ink);
        }
    }

    void pickProduct()
    {
        auto& w = e.world;
        rect(1030, 110, 386, 502, panel);
        label("Dodaj do stosu " + w.label(selected), 1052, 132, 25, ink, true);
        label("Poziom " + to_string(pickLevel) + "   /   Kliknij produkt, aby go dodać", 1052, 174,
              17, muted);
        for (int sku = 1; sku <= 8; ++sku)
        {
            float y = 218 + 70 * ((sku - 1) / 2);
            if (button(name(sku), 1052 + 175 * ((sku - 1) % 2), y, 166, 57))
            {
                int id = e.receive(sku, selected, pickLevel);
                if (id)
                {
                    product = sku;
                    deliveryNote =
                        "Zlecono: " + name(sku) + " #" + to_string(id) + " do " + w.label(selected);
                }
                else
                {
                    deliveryNote = "Miejsce już niedostępne.";
                }
                noteTime = 4;
                pickLevel = 0;
                return;
            }
        }
        if (button("Anuluj", 1052, 535, 341, 50))
        {
            pickLevel = 0;
        }
    }

    void orderPanel(float dt, float wheel)
    {
        auto& w = e.world;
        if (pickLevel)
        {
            pickProduct();
            return;
        }
        noteTime -= dt;
        if (button(catalog && !delivery ? "Zwiń produkty" : "+ Nowe zamówienie", 1030, 110, 211, 50,
                   !catalog))
        {
            catalog = !catalog || delivery;
            delivery = false;
            dragging = false;
        }
        if (button(delivery ? "Zwiń dostawę" : "+ Dostawa", 1251, 110, 165, 50, delivery))
        {
            delivery = !delivery;
            catalog = delivery;
            if (delivery)
            {
                explain = false;
            }
            noteTime = 0;
            dragging = false;
        }
        // Keep the newest order visible when the list shrinks.
        int count = int(e.jobs.size());
        auto rows = [](float h)
        {
            return std::max(2, 10 - int(std::ceil(h / 34)));
        };
        bool atEnd = first + rows(slide) >= count;
        slide = std::clamp(slide + (catalog ? 1 : -1) * dt * 1700, 0.f, 272.f);
        if (slide > 0)
        {
            BeginScissorMode(1030, 174, 386, int(slide));
            float y = 174 + slide - 272;
            rect(1030, y, 386, 260, panel);
            label(delivery ? "Wybierz produkt" : "Produkty", 1052, y + 9, 22, ink, true);
            label("Dostępne sztuki", 1252, y + 12, 17, muted);
            for (int id = 1; id <= 8; ++id)
            {
                if (button(name(id) + "   " + to_string(e.available(id)),
                           1052 + 175 * ((id - 1) % 2), y + 43 + 39 * ((id - 1) / 2), 166, 33,
                           product == id) &&
                    mouse.y >= 174 && catalog)
                {
                    product = id;
                    explain = false;
                    if (delivery)
                    {
                        noteTime = 0;
                        continue;
                    }
                    for (auto [bin, sku] : w.contents)
                    {
                        if (sku == product && !ordered(bin) && w.source(bin) >= 0)
                        {
                            selected = w.source(bin);
                            break;
                        }
                    }
                }
            }
            if (delivery)
            {
                label("Dodaj losowo", 1052, y + 214, 18, ink, true);
                for (int i = 0; i < 3; ++i)
                {
                    int amount = i == 0 ? 1 : i == 1 ? 5 : 10;
                    if (button("+" + to_string(amount), 1187 + 71 * i, y + 204, 64, 43) &&
                        slide == 272)
                    {
                        auto added = e.receiveRandom(amount);
                        deliveryNote =
                            "Zlecono: " + to_string(added.size()) + " z " + to_string(amount);
                        if (!added.empty())
                        {
                            int last = added.back();
                            selected = e.jobs.back().destination;
                            product = w.contents.at(last);
                            deliveryNote +=
                                "   /   ostatni #" + to_string(last) + " w " + w.label(selected);
                        }
                        noteTime = 5;
                    }
                }
            }
            else if (e.available(product))
            {
                if (button("Zamów   /   " + name(product), 1052, y + 204, 341, 43, true) &&
                    mouse.y >= 174 && catalog)
                {
                    if (e.order(product))
                    {
                        focus = count++;
                        selected = e.jobs.back().source;
                        explain = true;
                        atEnd = true;
                    }
                    else
                    {
                        deliveryNote = "Brak miejsca na przełożenia.";
                        noteTime = 4;
                    }
                }
            }
            else
            {
                rect(1052, y + 204, 341, 43, bg);
                label("Brak dostępnych sztuk", 1120, y + 213, 20, muted, true);
            }
            EndScissorMode();
        }
        if (delivery && slide == 272)
        {
            deliverySummary();
            return;
        }
        if (!delivery && noteTime > 0)
        {
            rect(32, 320, 344, 44, panel);
            label(deliveryNote, 46, 330, 18, gold, true);
        }
        float top = 174 + slide, listY = top + 51;
        int visible = rows(slide), limit = std::max(0, count - visible);
        first = atEnd ? limit : std::clamp(first, 0, limit);
        rect(1030, top, 386, 438 - slide, panel);
        label("Zlecenia", 1052, top + 10, 24, ink, true);
        if (!count)
        {
            label("Kolejka jest pusta", 1052, listY, 20, ink);
            bool example = mode == 2 && seed == 0;
            label(example ? "Zamów lampki, potem termos." : "Zamów latarkę i porównaj czasy.", 1052,
                  listY + 32, 18, muted);
            label(example ? "R2 poczeka na zwolnienie C2." : "Kliknij Start, aby ruszyć.", 1052,
                  listY + 64, 18, example ? gold : mint);
            return;
        }
        if (CheckCollisionPointRec(mouse, {1030, top, 386, 438 - slide}))
        {
            scrollRemainder += wheel * 2;
            int delta = int(scrollRemainder);
            scrollRemainder -= delta;
            first = std::clamp(first - delta, 0, limit);
        }
        if (limit > 0)
        {
            float track = visible * 34.f, thumb = std::max(23.f, track * visible / count);
            float pos = listY + (track - thumb) * first / limit;
            if (click && CheckCollisionPointRec(mouse, {1391, listY, 22, track}))
            {
                dragging = true;
                grab = mouse.y >= pos && mouse.y < pos + thumb ? mouse.y - pos : thumb / 2;
            }
            if (dragging)
            {
                first = std::clamp(
                    int(std::round((mouse.y - listY - grab) * limit / (track - thumb))), 0, limit);
                if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT))
                {
                    dragging = false;
                }
            }
            rect(1399, listY, 6, track, slate);
            rect(1397, listY + (track - thumb) * first / limit, 10, thumb, dragging ? mint : muted);
        }
        else
        {
            dragging = false;
        }
        label(to_string(first + 1) + " - " + to_string(std::min(count, first + visible)) + " / " +
                  to_string(count),
              1295, top + 14, 17, muted);
        for (int i = first; i < std::min(count, first + visible); ++i)
        {
            auto& j = e.jobs[i];
            float y = listY + 34 * (i - first);
            bool over = CheckCollisionPointRec(mouse, {1042, y, 346, 32});
            if (click && over && !delivery)
            {
                focus = i;
                selected = j.stackCell();
                explain = true;
            }
            if (explain && focus == i)
            {
                rect(1042, y, 346, 32, slate);
            }
            else if (over)
            {
                rect(1042, y, 346, 32, bg);
            }
            label("#" + to_string(i + 1), 1052, y + 5, 17, muted);
            Color productColor = j.delivered < 0 ? pink : ink;
            label((j.inbound() ? "+ " : "") + name(j.product), 1096, y + 4, 18,
                  j.inbound() ? cyan : productColor);
            string status = "Kolejka";
            if (j.done >= 0)
            {
                status = "Gotowe";
            }
            else if (j.delivered >= 0)
            {
                status = j.inbound() ? "Przyjęto" : "Wydano";
            }
            else if (e.bots[j.owner].job == i)
            {
                status = e.bots[j.owner].reason.empty() ? "W toku" : "Czeka";
            }
            label(status, 1244, y + 4, 18, j.done >= 0 ? muted : ink);
            label("R" + to_string(j.owner + 1), 1351, y + 4, 18, tint(j.owner), true);
        }
        label("Kliknij zlecenie, aby zobaczyć plan", 1052, 577, 17, muted);
    }

    int help = -1;

    struct ModeInfo
    {
        float x, width;
        const char *title, *line1, *line2;
    };

    static constexpr ModeInfo modes[] = {
        {248, 108, "1 robot", "R1 porównuje dostępne sztuki i wybiera tę,",
         "którą może najszybciej dostarczyć do wydania."},
        {364, 226, "2 roboty – optymalizacja", "System wybiera robota i pojemnik z najkrótszym",
         "czasem do wydania. Liczy jazdę, przekładanie i czekanie."},
        {598, 244, "2 roboty – bez optymalizacji",
         "R1 i R2 dostają zlecenia na zmianę. Każdy bierze",
         "dostępny pojemnik z najniższym numerem."}};

    void modeButtons()
    {
        help = -1;
        for (int i = 0; i < 3; ++i)
        {
            auto& m = modes[i];
            Vector2 icon{m.x + m.width - 20, 46};
            bool hint = CheckCollisionPointCircle(mouse, icon, 16);
            bool over = CheckCollisionPointRec(mouse, {m.x, 24, m.width, 44});
            if (hint)
            {
                help = i;
            }
            else if (over && click)
            {
                reset(i);
            }
            Color fg = i == mode ? bg : ink;
            rect(m.x, 24, m.width, 44, i == mode ? mint : over ? Color{60, 84, 108, 255} : slate);
            label(m.title, m.x + 11, 36, 17, fg, true);
            DrawCircleV(icon, 11, hint ? gold : fg);
            label("?", icon.x - 4, icon.y - 11, 18, hint || i != mode ? bg : mint, true);
        }
    }

    void tooltip() const
    {
        if (help < 0)
        {
            return;
        }
        auto& m = modes[help];
        float x = m.x + m.width - 280;
        rect(x, 80, 480, 108, mint);
        rect(x + 1, 81, 478, 106, panel);
        label(m.title, x + 16, 90, 20, mint, true);
        label(m.line1, x + 16, 121, 18, ink);
        label(m.line2, x + 16, 146, 18, ink);
    }

    void applySeed(unsigned value)
    {
        seed = value;
        reset(mode, e.world.w, e.world.h, e.world.depth);
    }

    void seedControls()
    {
        Rectangle field{560, 747, 128, 39};
        bool hover = CheckCollisionPointRec(mouse, field);
        if (click && hover)
        {
            if (!editingSeed)
            {
                seedText.clear();
            }
            editingSeed = true;
        }
        if (editingSeed)
        {
            for (int c = GetCharPressed(); c; c = GetCharPressed())
            {
                if (c >= '0' && c <= '9' && seedText.size() < 9)
                {
                    seedText += char(c);
                }
            }
            if (IsKeyPressed(KEY_BACKSPACE) && !seedText.empty())
            {
                seedText.pop_back();
            }
        }
        label("Seed", 506, 754, 19, muted, true);
        rect(field.x, field.y, field.width, field.height, editingSeed ? mint : slate);
        label(seedText + (editingSeed ? "|" : ""), 570, 754, 19, editingSeed ? bg : ink, true);
        bool apply = button("Wczytaj", 697, 747, 100, 39);
        bool randomize = button("Losuj", 806, 747, 93, 39);
        bool classic = button("Demo", 908, 747, 99, 39);
        if (randomize)
        {
            applySeed(GetRandomValue(1, 999999999));
        }
        else if (classic)
        {
            applySeed(0);
        }
        else if ((apply ||
                  (editingSeed && (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)))) &&
                 !seedText.empty())
        {
            applySeed(unsigned(std::stoul(seedText)));
        }
        else if (click && !hover)
        {
            editingSeed = false;
            seedText = to_string(seed);
        }
        if (hover || editingSeed || CheckCollisionPointRec(mouse, {697, 747, 310, 39}))
        {
            rect(450, 698, 558, 40, panel);
            label("Zmiana planszy resetuje zapas i kolejkę. Seed 0 = układ demo.", 464, 707, 17,
                  ink);
        }
    }

    void ui(float dt, float wheel)
    {
        auto& w = e.world;
        DrawRectangle(0, 0, W, 92, panel);
        for (int i = 0; i < 3; ++i)
        {
            rect(32, 27 + 12 * i, 33, 8, i == 1 ? ink : mint);
        }
        label("StackShift", 80, 21, 36, ink, true);
        modeButtons();
        label("KROK", 860, 21, 15, muted, true);
        label(to_string(e.tick), 860, 40, 19, ink, true);
        if (button(paused ? (e.tick ? "Wznów" : "Start") : "Pauza", 935, 24, 116, 44, paused) ||
            IsKeyPressed(KEY_SPACE))
        {
            paused = !paused;
        }
        if (button("Krok", 1061, 24, 100, 44) || IsKeyPressed(KEY_N))
        {
            paused = true;
            phase = 0;
            e.advance();
        }
        if (button(to_string(speed) + "×", 1171, 24, 76, 44))
        {
            speed = speed == 4 ? 1 : speed * 2;
        }
        if (button("Restart", 1257, 24, 151, 44) || IsKeyPressed(KEY_R))
        {
            reset(mode, w.w, w.h, w.depth);
        }

        seedControls();
        if (button("Analityka", 789, 200, 218, 43))
        {
            stats.open = true;
        }
        if (button(e.automatic ? "Auto: włączone" : "Auto: wyłączone", 789, 110, 218, 43,
                   e.automatic))
        {
            e.automatic = !e.automatic;
            if (e.automatic)
            {
                paused = false;
            }
        }
        if (e.automatic)
        {
            label("Popyt: " + name(e.popularProduct()), 797, 161, 18, mint, true);
        }
        label("MAGAZYN   /   " + to_string(w.w) + " × " + to_string(w.h) + " × " +
                  to_string(w.depth),
              32, 116, 18, muted, true);
        label("Wydano   " + to_string(e.served) + " / " + to_string(e.served + e.reserved.size()) +
                  "      Przełożenia   " + to_string(e.shifts),
              32, 145, 22, ink, true);
        DrawCircle(40, 195, 7, pink);
        label("Zamówiony produkt", 57, 183, 18, ink);
        DrawCircle(40, 222, 7, gold);
        label("Wybrany produkt", 57, 210, 18, ink);
        DrawCircle(40, 249, 7, Color{64, 122, 154, 255});
        label("Inne produkty", 57, 237, 18, ink);
        int stock = 0;
        for (int p = 1; p <= 8; ++p)
        {
            stock += e.available(p);
        }
        label("Dostępne   " + to_string(stock) + "     Rezerwacje   " +
                  to_string(e.reserved.size()),
              32, 277, 19, muted, true);
        if (!e.incoming.empty())
        {
            label("Do przyjęcia   " + to_string(e.incoming.size()) +
                      (paused ? "    /    Start lub Krok" : ""),
                  32, 301, 18, cyan, true);
        }
        label("PPM   obrót      Kółko   zoom      Klik   przekrój", 32, 759, 18, muted);
        for (int i = 0; i < int(e.bots.size()); ++i)
        {
            auto& b = e.bots[i];
            float x = 32 + 498 * i;
            rect(x, 796, 480, 80, panel);
            rect(x + 15, 812, 50, 48, tint(i));
            label("R" + to_string(i + 1), x + 26, 821, 22, bg, true);
            string title = b.cell == b.home ? "Baza" : "W trasie";
            if (b.job >= 0)
            {
                auto j = e.jobs[b.job];
                title = "#" + to_string(b.job + 1) + "   " + name(j.product) + "   /   " +
                        w.label(j.stackCell());
            }
            label(title, x + 82, 806, 21, ink, true);
            if (e.receivingActive(i))
            {
                string status = b.reason;
                if (status.empty())
                {
                    if (b.cargo)
                    {
                        status = "Wiezie do stosu";
                    }
                    else
                    {
                        status = b.plan.path.front().action == Pickup ? "Odbiera dostawę"
                                                                      : "Jedzie po dostawę";
                    }
                }
                label(status, x + 82, 836, 18, cyan);
                if (CheckCollisionPointRec(mouse, {x + 298, 814, 169, 44}))
                {
                    rect(x, 740, 480, 45, panel);
                    label("Przewiń całą symulację do odłożenia tej sztuki.", x + 15, 751, 18, ink);
                }
                if (button("Pomiń przyjęcie", x + 298, 814, 169, 44))
                {
                    e.skipReceiving(i);
                    phase = 0;
                }
            }
            else
            {
                label(state(b, w), x + 82, 836, 19, b.reason.empty() ? muted : gold);
            }
        }
        orderPanel(dt, wheel);
        rect(1030, 626, 386, 250, panel);
        if (!delivery && !pickLevel && focus >= 0 &&
            button(explain ? "Stos" : "Plan", 1313, 634, 80, 34))
        {
            explain = !explain;
        }
        if (explain)
        {
            decisionPanel();
        }
        else
        {
            auto& stack = w.stacks[selected];
            label("Stos " + w.label(selected), 1052, 638, 24, ink, true);
            label(to_string(stack.size()) + " / " + to_string(w.depth), 1210, 641, 20, muted);
            float dy = 180.f / w.depth;
            for (int i = 0; i < w.depth; ++i)
            {
                float y = 865 - (i + 1) * dy;
                if (i + 1 == e.nextLevel(selected) && e.freeSlots(selected) > 0)
                {
                    string action =
                        delivery ? "+  " + name(product) + "   /   poziom " + to_string(i + 1)
                                 : "+  Wybierz produkt   /   poziom " + to_string(i + 1);
                    if (click && CheckCollisionPointRec(mouse, {1052, y, 341, dy - 2}))
                    {
                        if (delivery)
                        {
                            int id = e.receive(product, selected, i + 1);
                            if (id)
                            {
                                deliveryNote = "Zlecono: " + name(product) + " #" + to_string(id) +
                                               " do " + w.label(selected);
                                noteTime = 5;
                            }
                        }
                        else
                        {
                            pickLevel = i + 1;
                            catalog = false;
                            slide = 0;
                            dragging = false;
                        }
                    }
                    if (i + 1 == e.nextLevel(selected))
                    {
                        rect(1052, y, 341, dy - 2, mint);
                        label(action, 1066, y + (dy - std::min(19.f, dy - 3)) / 2 - 2,
                              std::min(19.f, dy - 3), bg, true);
                        continue;
                    }
                }
                int id = i < int(stack.size()) ? stack[i] : 0;
                auto pending = std::find_if(e.jobs.begin(), e.jobs.end(),
                                            [&](const Job& j)
                                            {
                                                return j.destination == selected &&
                                                       j.delivered < 0 && j.level == i + 1;
                                            });
                if (pending != e.jobs.end())
                {
                    rect(1052, y, 341, dy - 2, bg);
                    float size = std::min(19.f, dy - 3);
                    label(to_string(i + 1) + "     Dostawa: " + name(pending->product) + " #" +
                              to_string(pending->bin),
                          1066, y + (dy - size) / 2 - 2, size, cyan);
                    continue;
                }
                int sku = id ? w.contents.at(id) : 0;
                bool marked = ordered(id) || sku == product;
                Color rowColor = id ? slate : bg;
                Color textColor = id ? ink : muted;
                if (marked)
                {
                    rowColor = ordered(id) ? pink : gold;
                    textColor = bg;
                }
                rect(1052, y, 341, dy - 2, rowColor);
                float size = std::min(19.f, dy - 3);
                string item;
                if (id)
                {
                    item = name(sku) + "    #" + to_string(id);
                }
                else
                {
                    item = e.locked(selected) ? "stos zarezerwowany" : "wolne";
                }
                label(to_string(i + 1) + "     " + item, 1066, y + (dy - size) / 2 - 2, size,
                      textColor);
            }
        }
    }
};
} // namespace
int main(int argc, char** argv)
try
{
    Demo demo;
    bool smoke = argc == 2 && string(argv[1]) == "--smoke";
    if (!smoke)
    {
        demo.seed = std::random_device{}() % 999999999u + 1;
    }
    if (argc == 4)
    {
        demo.reset(3, std::stoi(argv[1]), std::stoi(argv[2]), std::stoi(argv[3]));
    }
    else if (argc == 1 || smoke)
    {
        demo.reset(1);
    }
    else
    {
        throw std::invalid_argument("arguments");
    }
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
    InitWindow(1200, 750, "StackShift");
    if (!IsWindowReady())
    {
        return 2;
    }
    SetWindowMinSize(864, 540);
    normal = font("C:/Windows/Fonts/segoeui.ttf");
    bold = font("C:/Windows/Fonts/segoeuib.ttf");
    auto canvas = LoadRenderTexture(W, H);
    SetTextureFilter(canvas.texture, TEXTURE_FILTER_BILINEAR);
    SetTargetFPS(smoke ? 0 : 60);
    int testFrame = 0;
    while (!WindowShouldClose())
    {
        float scale = std::min(GetScreenWidth() / float(W), GetScreenHeight() / float(H));
        Vector2 offset = {(GetScreenWidth() - W * scale) / 2, (GetScreenHeight() - H * scale) / 2};
        mouse = Vector2Scale(Vector2Subtract(GetMousePosition(), offset), 1 / scale);
        click = !smoke && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        float wheel = smoke ? 0 : GetMouseWheelMove();
        if (smoke)
        {
            mouse = {-1, -1};
        }
        if (smoke)
        {
            ++testFrame;
            if (!demo.paused)
            {
                demo.e.advance();
            }
            switch (testFrame)
            {
            case 52:
            case 152:
            case 175:
                mouse = {1140, 138};
                break;
            case 2:
            case 4:
            case 53:
            case 55:
            case 68:
                mouse = {1130, 398};
                break;
            case 3:
            case 54:
                mouse = {1290, 232};
                break;
            case 5:
            case 49:
            case 56:
                mouse = {960, 44};
                break;
            case 50:
                mouse = {1090, 44};
                break;
            case 51:
                mouse = {620, 44};
                break;
            case 67:
                mouse = {1100, 268};
                break;
            case 151:
                mouse = {478, 44};
                break;
            case 176:
                mouse = {1110, 268};
                break;
            case 153:
                mouse = {1280, 349};
                break;
            case 154:
                mouse = {1100, 398};
                break;
            case 156:
                mouse = {1340, 644};
                break;
            case 157:
                mouse = {1140, 240};
                break;
            case 158:
                mouse = {970, 44};
                break;
            case 6:
            case 65:
            case 155:
            case 190:
                mouse = {1100, 135};
                break;
            case 66:
                mouse = {1100, 135};
                break;
            case 187:
                mouse = {1280, 269};
                break;
            case 191:
            case 193:
                mouse = {1200, 320};
                wheel = testFrame == 191 ? 3 : -3;
                break;
            case 192:
                mouse = {1150, 240};
                break;
            case 194:
                mouse = {1400, 225};
                break;
            case 195:
                mouse = {336, 46};
                break;
            case 196:
                mouse = {570, 46};
                break;
            case 197:
                mouse = {822, 46};
                break;
            case 198:
                mouse = {478, 44};
                break;
            case 199:
            case 205:
                mouse = {1320, 135};
                break;
            case 200:
                mouse = {1290, 349};
                break;
            case 202:
                mouse = {1140, 704};
                break;
            case 203:
                mouse = {1285, 395};
                break;
            case 206:
                mouse = {578, 355};
                break;
            case 207:
                mouse = {1130, 752};
                break;
            case 209:
                mouse = {1300, 242};
                break;
            case 210:
                mouse = {840, 762};
                break;
            case 211:
                mouse = {610, 766};
                break;
            case 212:
                demo.seedText = "7821";
                mouse = {745, 766};
                break;
            case 213:
                mouse = {620, 44};
                break;
            case 214:
                mouse = {1300, 44};
                break;
            case 215:
                mouse = {960, 766};
                break;
            case 216:
                mouse = {1140, 704};
                break;
            case 217:
                mouse = {1290, 242};
                break;
            case 218:
                mouse = {970, 44};
                break;
            case 229:
                mouse = {400, 830};
                break;
            case 230:
                mouse = {478, 44};
                break;
            case 231:
            case 235:
                mouse = {1120, 135};
                break;
            case 232:
                mouse = {1290, 345};
                break;
            case 233:
            case 234:
                mouse = {1100, 398};
                break;
            case 237:
            case 259:
                mouse = {882, 129};
                break;
            case 260:
                mouse = {876, 222};
                break;
            case 262:
                mouse = {490, 45};
                break;
            case 263:
                mouse = {926, 176};
                break;
            case 265:
                mouse = {1180, 173};
                break;
            case 266:
                mouse = {1190, 43};
                break;
            }
            if ((testFrame >= 177 && testFrame <= 186) || testFrame == 188 || testFrame == 189)
            {
                mouse = {1150, 398};
            }
            click = mouse.x >= 0 && !wheel && (testFrame < 195 || testFrame > 197);
        }
        else if (!demo.paused)
        {
            demo.phase += std::min(GetFrameTime(), .1f) * demo.speed * 3;
            while (demo.phase >= 1)
            {
                demo.e.advance();
                demo.phase -= 1;
            }
        }
        BeginTextureMode(canvas);
        ClearBackground(bg);
        if (demo.stats.open)
        {
            demo.stats.draw(demo.e, demo.seed, demo.paused);
        }
        else
        {
            BeginScissorMode(0, 92, 1028, 700);
            demo.scene(scale);
            EndScissorMode();
            demo.ui(smoke ? 1.f : GetFrameTime(), wheel);
            demo.tooltip();
        }
        EndTextureMode();
        BeginDrawing();
        ClearBackground(bg);
        DrawTexturePro(canvas.texture, {0, 0, W, -H}, {offset.x, offset.y, W * scale, H * scale},
                       {0, 0}, 0, WHITE);
        EndDrawing();
        if (smoke)
        {
            static const std::map<int, const char*> screenshots{
                {1, "start.png"},  {14, "demo.png"},     {65, "conflict.png"},
                {155, "plan.png"}, {189, "catalog.png"}, {192, "orders.png"},
            };
            if (auto it = screenshots.find(testFrame); it != screenshots.end())
            {
                auto image = LoadImageFromTexture(canvas.texture);
                ImageFlipVertical(&image);
                ExportImage(image, it->second);
                UnloadImage(image);
            }
            if (testFrame == 1 && (!demo.paused || !demo.e.jobs.empty() || demo.e.tick))
            {
                return 1;
            }
            if (testFrame == 1)
            {
                demo.catalog = true;
            }
            if (testFrame == 4 && (demo.e.reserved.size() != 2 || demo.e.tick))
            {
                return 2;
            }
            if (testFrame == 6 && (demo.e.bots[1].job != 1 || demo.e.bots[0].job != 0))
            {
                return 3;
            }
            if (testFrame == 49 && (!demo.paused || demo.e.served != 2 || !demo.e.idle()))
            {
                return 4;
            }
            if (testFrame == 50 && demo.e.tick != 45)
            {
                return 5;
            }
            if (testFrame == 51 && (!demo.paused || !demo.e.jobs.empty()))
            {
                return 6;
            }
            if (testFrame == 57 && demo.e.bots[1].reason.find("C2") == string::npos)
            {
                return 7;
            }
            if (testFrame == 68 && demo.e.jobs.size() != 3)
            {
                return 8;
            }
            if (testFrame == 151)
            {
                if (!demo.paused || demo.e.tick || !demo.e.jobs.empty() || demo.e.available(8) != 9)
                {
                    return 9;
                }
            }
            if (testFrame == 155 && (!demo.explain || demo.e.jobs.at(0).decision.pairs != 18))
            {
                return 10;
            }
            if (testFrame == 156 && demo.explain)
            {
                return 11;
            }
            if (testFrame == 157 && !demo.explain)
            {
                return 12;
            }
            if (testFrame == 174)
            {
                if (demo.e.served != 1 || demo.e.world.contents.size() != 66 ||
                    demo.e.bots[0].cargo)
                {
                    return 13;
                }
            }
            if (testFrame == 189 && (!demo.catalog || demo.e.jobs.size() != 13))
            {
                return 14;
            }
            if (testFrame == 190 && (demo.catalog || demo.first != 3))
            {
                return 15;
            }
            if (testFrame == 191 && demo.first != 0)
            {
                return 16;
            }
            if (testFrame == 192 && demo.focus != 0)
            {
                return 17;
            }
            if (testFrame == 193 && demo.first != 3)
            {
                return 18;
            }
            if (testFrame == 194)
            {
                if (demo.first != 0)
                {
                    return 19;
                }
            }
            if (testFrame >= 195 && testFrame <= 197)
            {
                if (demo.help != testFrame - 195 || demo.mode != 1 || demo.e.jobs.size() != 13)
                {
                    return 20;
                }
                auto image = LoadImageFromTexture(canvas.texture);
                ImageFlipVertical(&image);
                ExportImage(image, TextFormat("help%i.png", demo.help));
                UnloadImage(image);
            }
            if (testFrame == 201 || testFrame == 204)
            {
                auto image = LoadImageFromTexture(canvas.texture);
                ImageFlipVertical(&image);
                ExportImage(image, testFrame == 201 ? "delivery.png" : "random.png");
                UnloadImage(image);
            }
            if (testFrame == 200 && (!demo.delivery || demo.product != 8 || demo.selected != 11))
            {
                return 21;
            }
            if (testFrame == 202 &&
                (demo.e.available(8) != 9 || demo.e.world.stacks[11].size() != 3 ||
                 demo.e.incoming.size() != 1))
            {
                return 22;
            }
            if (testFrame == 203 && demo.e.world.contents.size() != 73)
            {
                return 23;
            }
            if (testFrame == 205)
            {
                if (demo.delivery || demo.catalog)
                {
                    return 24;
                }
            }
            if (testFrame == 206 && demo.selected != 12)
            {
                return 25;
            }
            if (testFrame == 208 || testFrame == 213)
            {
                if (testFrame == 208 && demo.pickLevel != 3)
                {
                    return 26;
                }
                auto image = LoadImageFromTexture(canvas.texture);
                ImageFlipVertical(&image);
                ExportImage(image, testFrame == 208 ? "slot.png" : "seed.png");
                UnloadImage(image);
            }
            if (testFrame == 209 && (demo.pickLevel || demo.e.incoming.size() != 7 ||
                                     demo.e.world.stacks[12].size() != 2))
            {
                return 27;
            }
            if (testFrame == 210 && !demo.seed)
            {
                return 28;
            }
            if (testFrame == 211 && !demo.editingSeed)
            {
                return 29;
            }
            if (testFrame >= 212 && testFrame <= 214 &&
                (demo.seed != 7821 || demo.e.world.stacks != World(5, 5, 4, 7821).stacks))
            {
                return 30;
            }
            if (testFrame == 215)
            {
                if (demo.seed || demo.e.world.stacks != World().stacks)
                {
                    return 31;
                }
            }
            if (testFrame == 228)
            {
                if (!demo.e.receivingActive(0) || !demo.e.bots[0].cargo)
                {
                    return 32;
                }
                auto image = LoadImageFromTexture(canvas.texture);
                ImageFlipVertical(&image);
                ExportImage(image, "receiving.png");
                UnloadImage(image);
            }
            if (testFrame == 229)
            {
                if (demo.e.available(2) != 4 || demo.e.world.stacks[11].size() != 4 ||
                    demo.e.served || demo.e.tick != demo.e.jobs[0].decision.eta)
                {
                    return 33;
                }
            }
            if (testFrame == 236)
            {
                if (demo.focus != 1 || !demo.e.jobs[1].decision.rerouted)
                {
                    return 34;
                }
                auto image = LoadImageFromTexture(canvas.texture);
                ImageFlipVertical(&image);
                ExportImage(image, "routing.png");
                UnloadImage(image);
            }
            if (testFrame == 259)
            {
                if (demo.e.automatic || demo.e.jobs.size() < 3)
                {
                    return 35;
                }
            }
            if (testFrame == 263 && demo.stats.task.valid())
            {
                demo.stats.task.wait();
            }
            if (testFrame == 261 || testFrame == 264)
            {
                if (!demo.stats.open || (testFrame == 264 && !demo.stats.result))
                {
                    return 36;
                }
                auto image = LoadImageFromTexture(canvas.texture);
                ImageFlipVertical(&image);
                ExportImage(image, testFrame == 261 ? "stats.png" : "benchmark.png");
                UnloadImage(image);
            }
            if (testFrame == 265 && demo.stats.notice.find("Zapisano") != 0)
            {
                return 37;
            }
            if (testFrame == 266)
            {
                if (demo.stats.open)
                {
                    return 38;
                }
                break;
            }
        }
    }
    UnloadRenderTexture(canvas);
    UnloadFont(normal);
    UnloadFont(bold);
    CloseWindow();
    return smoke && testFrame != 266;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << "\nStackShift.exe [width(5-26) height(5-26) depth(4-20)]\n";
    return 2;
}
