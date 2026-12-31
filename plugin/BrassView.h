// The window: the eight chairs, the hall from above, what the chosen musician does, a keyboard and the knobs.
#pragma once
#include "FaustVibeBrass.h"
#include "IControls.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>

using namespace iplug;
using namespace igraphics;

namespace view {
using namespace vibebrass;
const IColor ground{255, 27, 24, 20}, panel{255, 41, 36, 29}, line{255, 84, 71, 50}, gold{255, 232, 186, 88}, ivory{255, 244, 234, 212}, ink{255, 27, 24, 20}, faded{255, 178, 161, 131},
    off{255, 66, 56, 42}, brassy{255, 201, 142, 45}, floorColor{255, 54, 46, 35}, green{255, 116, 150, 110}, darkGreen{255, 66, 92, 63}, blind{255, 92, 84, 72};
constexpr float margin = 14, chairsTop = 56, chairsBottom = 112, middleTop = 120, middleBottom = 336, keysTop = 346, keysBottom = 428, knobsTop = 436, planWidth = 356;
constexpr int kFirstKnob = 100;
/// In the order of the two rows of knobs.
constexpr Each kOwn[] = {Each::Channel, Each::Level, Each::Breath, Each::Vibrato, Each::AutoVibrato, Each::VibratoRate, Each::Brightness, Each::Hand};
constexpr Whole kShared[] = {Whole::Hall, Whole::RoomLevel, Whole::Array, Whole::ArrayBack, Whole::ArrayHeight, Whole::Layout, Whole::Spacing,
                             Whole::Unison, Whole::Human, Whole::Variation, Whole::Equal, Whole::Noise, Whole::BendRange, Whole::Volume};

inline IText label(float size, const IColor &color, EAlign align = EAlign::Center) { return IText(size, color, "Roboto-Regular", align, EVAlign::Middle); }
/// The number of a parameter in the list of what a controller can move.
constexpr int movable(int index) { return index < kChairs * kEach ? index % kEach : kEach + index - kChairs * kEach; }

/// What the controls share: the chosen musician, and whether the next knob is for a MIDI controller.
struct Choice {
    int chair = 0;
    bool learning = false;
};

/// A knob; that of a musician follows the one who is chosen.
class Dial final : public IVKnobControl {
public:
    Dial(const IRECT &r, int index, const char *name, const IVStyle &style, FaustVibeBrass &p, Choice &c) : IVKnobControl(r, index, name, style, true), plug(p), choice(c) {}
    void OnMouseDown(float x, float y, const IMouseMod &mod) override {
        if (choice.learning) {
            choice.learning = false;
            plug.host.band().assignments().learn(movable(GetParamIdx()));
        } else IVKnobControl::OnMouseDown(x, y, mod);
    }
    void DrawPointer(IGraphics &g, float angle, float cx, float cy, float radius) override {
        g.DrawRadialLine(IsDisabled() ? faded : ivory, cx, cy, angle, mInnerPointerFrac * radius, mOuterPointerFrac * radius, &mBlend, mPointerThickness);
    }
    void follow(int index) {
        SetParamIdx(index);
        SetValue(plug.GetParam(index)->GetNormalized());
        SetDirty(false);
    }

private:
    FaustVibeBrass &plug;
    Choice &choice;
};
}

class BrassControl final : public IControl {
public:
    BrassControl(const IRECT &r, FaustVibeBrass &p) : IControl(r), plug(p) { mDblAsSingleClick = true; }
    bool IsDirty() override { return true; }           // what plays moves by itself
    view::Choice choice;

    void Draw(IGraphics &g) override {
        using namespace view;
        hits.clear();
        keys.clear();
        g.FillRect(ground, mRECT);
        cast = plug.host.cast();
        now = cast[std::size_t(choice.chair)];
        settle();
        header(g);
        chairs(g);
        plan(g);
        musician(g);
        keyboard(g);
    }

    void OnMouseDown(float x, float y, const IMouseMod &) override {
        if (press(x, y)) return;
        dragged = false;
        for (std::size_t k = hits.size(); k--;)        // the last one drawn is in front
            if (hits[k].rect.Contains(x, y)) {
                const auto action = hits[k].action;
                return action();
            }
    }
    void OnMouseDrag(float x, float y, float, float dy, const IMouseMod &) override {
        if (held >= 0) press(x, y);
        else if (dragged) plug.give(vibebrass::number(vibebrass::Whole::ArrayBack), plug.host.get(vibebrass::number(vibebrass::Whole::ArrayBack)) + dy / metre);
    }
    void OnMouseUp(float, float, const IMouseMod &) override {
        lift();
        dragged = false;
    }
    void OnPopupMenuSelection(IPopupMenu *selected, int) override {
        if (selected && selected->GetChosenItemIdx() >= 0 && picked) picked(selected->GetChosenItemIdx());
    }

private:
    struct Hit { IRECT rect; std::function<void()> action; };
    struct Key { IRECT rect; int note; bool black; };
    FaustVibeBrass &plug;
    vibebrass::Cast cast;
    std::shared_ptr<const vibebrass::Instrument> now, drawn;
    int followed = -1;
    std::vector<Hit> hits;
    std::vector<Key> keys;
    IPopupMenu menu;
    std::function<void(int)> picked;
    int held = -1, heldBy = 0;
    bool dragged = false;
    float metre = 10;                                  // pixels of the plan

    /// The knobs follow the musician who is chosen; those that change nothing are grey.
    void settle() {
        using namespace view;
        for (std::size_t k = 0; k < std::size(kOwn); ++k) {
            auto *c = static_cast<Dial *>(GetUI()->GetControlWithTag(kFirstKnob + int(k)));
            if (followed != choice.chair) c->follow(number(choice.chair, kOwn[k]));
            const bool dead = !now || (kOwn[k] == Each::Hand && !now->has(Mute::Plunger));
            if (c->IsDisabled() != dead) c->SetDisabled(dead);
        }
        followed = choice.chair;
        const bool hall = plug.host.get(number(Whole::Hall)) > .5;
        for (std::size_t k = 1; k < 5; ++k)
            if (auto *c = GetUI()->GetControlWithTag(kFirstKnob + int(std::size(kOwn) + k)); c->IsDisabled() == hall) c->SetDisabled(!hall);
    }
    void lift() {
        if (held >= 0) plug.host.key(heldBy, held, false);
        held = -1;
    }
    bool press(float x, float y) {
        const Key *found = nullptr;
        for (const auto &k : keys) if (k.rect.Contains(x, y) && (!found || k.black)) found = &k;
        if (!found) return lift(), false;
        if (found->note == held) return true;
        const int before = held;
        if (before < 0) heldBy = choice.chair;
        plug.host.key(heldBy, held = found->note, true);      // the new key first: a slur
        if (before >= 0) plug.host.key(heldBy, before, false);
        return true;
    }
    void button(IGraphics &g, IRECT r, const char *text, bool on, std::function<void()> action, float size = 14) {
        using namespace view;
        g.FillRoundRect(on ? gold : off, r, 5);
        g.DrawText(label(size, on ? ink : ivory), text, r);
        hits.push_back({r, std::move(action)});
    }
    void popup(const IRECT &under, const std::vector<std::string> &items, int checked, std::function<void(int)> action) {
        menu.Clear();
        for (std::size_t i = 0; i < items.size(); ++i) menu.AddItem(items[i].c_str(), -1, int(i) == checked ? IPopupMenu::Item::kChecked : IPopupMenu::Item::kNoFlags);
        picked = std::move(action);
        GetUI()->CreatePopupMenu(*this, menu, under);
    }

    void header(IGraphics &g) {
        using namespace view;
        g.DrawText(label(22, gold, EAlign::Near), "Faust VibeBrass", {margin, 6, 190, 36});
        g.DrawText(label(11, faded, EAlign::Near), "version " PLUG_VERSION_STR, {margin, 34, 190, 50});
        const IRECT box{190, 14, 450, 44};
        const int seated = plug.host.ensemble();
        g.FillRoundRect(panel, box, 5);
        g.DrawRoundRect(line, box, 5);
        g.DrawText(label(17, ivory, EAlign::Near), seated < 0 ? "Another ensemble" : offered()[std::size_t(seated)].name, box.GetPadded(-10, 0, -30, 0));
        g.FillTriangle(gold, box.R - 24, 25, box.R - 12, 25, box.R - 18, 33);
        hits.push_back({box, [this, box, seated] {
            std::vector<std::string> names;
            for (const auto &e : offered()) names.push_back(e.name);
            popup(box, names, seated, [this](int e) {
                plug.host.stop();
                for (const auto &[index, value] : BrassHost::form(e)) plug.give(index, value);
                choice.chair = 0;
            });
        }});
        button(g, {458, 14, 520, 44}, "Demo", plug.host.demo(), [this] { plug.host.demo(!plug.host.demo()); });
        button(g, {526, 14, 588, 44}, "Stop", false, [this] { plug.host.stop(); });
        auto &midi = plug.host.band().assignments();
        const bool waits = choice.learning || midi.learning() >= 0;
        const IRECT learn{594, 14, 684, 44};
        button(g, learn, "MIDI learn", waits, [this, learn, waits] {
            auto &midi = plug.host.band().assignments();
            if (waits) return choice.learning = false, midi.cancel();
            popup(learn, {"A controller for a knob...", "Back to the usual controllers"}, -1, [this](int k) {
                if (k == 0) choice.learning = true;
                else plug.host.band().assignments().clear();
            });
        });
        std::string right = "Load " + std::to_string(int(std::lround(100 * plug.host.band().load()))) + " %";
        if (choice.learning) right = "Click a knob";
        else if (const int k = midi.learning(); k >= 0) {
            const std::string name = parameter(k < kEach ? k : kChairs * kEach + k - kEach).name;
            right = "Move the controller for: " + (k < kEach ? name.substr(2) : name);
        } else if (plug.host.demo()) right = plug.host.piece().title;
        else if (plug.host.band().refused()) right += "   No such note for musician " + std::to_string(plug.host.band().refusedBy() + 1) + ": " + noteName(plug.host.band().refusedNote());
        g.DrawText(label(13, faded, EAlign::Far), right.c_str(), {692, 14, mRECT.R - margin, 44});
    }

    void chairs(IGraphics &g) {
        using namespace view;
        const float w = (mRECT.W() - 2 * margin + 6) / float(kChairs);
        const bool unison = plug.host.get(number(Whole::Unison)) > .5;
        for (int k = 0; k < kChairs; ++k) {
            const IRECT r{margin + float(k) * w, chairsTop, margin + float(k + 1) * w - 6, chairsBottom};
            const auto &who = cast[std::size_t(k)];
            const int note = plug.host.band().playing(k), channel = int(plug.host.get(number(k, Each::Channel)));
            g.FillRoundRect(note >= 0 ? brassy : panel, r, 5);
            g.DrawRoundRect(k == choice.chair ? gold : line, r, 5, nullptr, k == choice.chair ? 2.f : 1.f);
            const IColor soft = note >= 0 ? ink : faded;
            const std::string heard = !who ? "" : unison ? "unison" : channel ? "ch. " + std::to_string(channel) : "all ch.";
            g.DrawText(label(12, soft, EAlign::Near), (std::to_string(k + 1) + (note >= 0 ? "   " + noteName(note) : "")).c_str(), {r.L + 8, r.T + 4, r.R - 8, r.T + 24});
            g.DrawText(label(12, soft, EAlign::Far), heard.c_str(), {r.L + 8, r.T + 4, r.R - 8, r.T + 24});
            const IRECT name{r.L, r.T + 24, r.R, r.B};
            g.DrawText(label(15, note >= 0 ? ink : who ? ivory : faded, EAlign::Near), parameter(kInstrumentOf + k).choices[who ? std::size_t(plug.host.get(kInstrumentOf + k)) : 0].c_str(), {r.L + 8, name.T, r.R - 22, name.B});
            g.FillTriangle(note >= 0 ? ink : gold, r.R - 18, name.MH() - 3, r.R - 8, name.MH() - 3, r.R - 13, name.MH() + 4);
            hits.push_back({r, [this, k] { choice.chair = k; }});
            hits.push_back({name, [this, k, r] {
                choice.chair = k;
                popup(r, parameter(kInstrumentOf + k).choices, int(plug.host.get(kInstrumentOf + k)), [this, k](int i) { plug.give(kInstrumentOf + k, i); });
            }});
        }
    }

    /// The hall from above, the stage at the top.
    void plan(IGraphics &g) {
        using namespace view;
        const IRECT all{margin, middleTop, margin + planWidth, middleBottom};
        g.FillRoundRect(panel, all, 6);
        const Scene scene = plug.host.band().scene();
        std::vector<int> seated;
        for (int k = 0; k < kChairs; ++k) if (cast[std::size_t(k)]) seated.push_back(k);
        if (scene.hall == Hall::None) {
            g.DrawText(label(14, faded), "No hall: the musicians alone, on both sides alike", all);
            return;
        }
        const HallShape &h = hall(scene.hall);
        const auto m = microphonePlace(scene);
        const auto places = seats(scene.layout, scene.spacing, int(seated.size()));
        // What matters: from behind the last musician to behind the microphones
        double last = -1.5, aside = 2;
        for (const auto &p : places) last = std::min(last, p.y), aside = std::max(aside, std::abs(p.x) + 1);
        const double from = std::max(0., h.conductor[1] + last - 1.4), to = std::min(h.size[1], std::max(m[1], h.conductor[1]) + 1.2);
        metre = float(std::min((all.W() - 20) / std::min(h.size[0], 2 * aside), (all.H() - 20) / (to - from)));
        const float left = all.MW() - float(h.conductor[0]) * metre, top = all.T + 10;
        const auto at = [&](double x, double y) { return std::pair<float, float>{left + float(x) * metre, top + float(y - from) * metre}; };
        const IRECT inside = IRECT(left, top, left + float(h.size[0]) * metre, top + float(to - from) * metre).Intersect(all.GetPadded(-10));
        g.FillRect(floorColor, inside);
        if (from == 0) g.DrawLine(line, inside.L, inside.T, inside.R, inside.T, nullptr, 2);      // the wall
        const auto [cx, cy] = at(h.conductor[0], h.conductor[1]);
        g.DrawLine(line, cx - 6, cy, cx + 6, cy, nullptr, 2);
        for (std::size_t s = 0; s < places.size(); ++s) {
            const int k = seated[s];
            const auto [x, y] = at(std::clamp(h.conductor[0] + places[s].x, kGap, h.size[0] - kGap), std::clamp(h.conductor[1] + places[s].y, kGap, h.size[1] - kGap));
            const bool plays = plug.host.band().playing(k) >= 0;
            const double yaw = places[s].yaw * 3.14159265 / 180;     // towards the hall, that is down
            const float dx = float(std::sin(yaw)), dy = float(std::cos(yaw)), r = std::clamp(.35f * metre, 9.f, 15.f);
            g.DrawLine(plays ? gold : faded, x, y, x + 1.9f * r * dx, y + 1.9f * r * dy, nullptr, 3);
            g.FillCircle(plays ? gold : k == choice.chair ? brassy : off, x, y, r);
            g.DrawCircle(k == choice.chair ? gold : line, x, y, r, nullptr, 1.5f);
            g.DrawText(label(12, plays ? ink : ivory), std::to_string(k + 1).c_str(), {x - r, y - r, x + r, y + r});
            hits.push_back({{x - r, y - r, x + r, y + r}, [this, k] { choice.chair = k; }});
        }
        const auto [mx, my] = at(m[0], m[1]);
        g.FillCircle(ivory, mx - 5, my, 4);
        g.FillCircle(ivory, mx + 5, my, 4);
        g.DrawText(label(11, faded, EAlign::Near), parameter(number(Whole::Array)).choices[std::size_t(scene.array)].c_str(), {mx + 14, my - 8, mx + 110, my + 8});
        hits.push_back({{mx - 14, my - 12, mx + 14, my + 12}, [this] { dragged = true; }});
        g.DrawText(label(12, faded, EAlign::Near), parameter(number(Whole::Hall)).choices[std::size_t(scene.hall)].c_str(), {all.L + 18, all.B - 34, all.R, all.B - 14});
    }

    /// The articulations and the mutes of the one who is chosen.
    void musician(IGraphics &g) {
        using namespace view;
        const IRECT all{margin + planWidth + 8, middleTop, mRECT.R - margin, middleBottom};
        g.FillRoundRect(panel, all, 6);
        const IRECT in = all.GetPadded(-14);
        g.DrawText(label(18, gold, EAlign::Near), ("Musician " + std::to_string(choice.chair + 1) + (now ? ": " + now->name : ": nobody")).c_str(), {in.L, in.T, in.R, in.T + 26});
        if (!now) {
            g.DrawText(label(14, faded, EAlign::Near), "Click \"Nobody\" in the row above to give this chair an instrument.", {in.L, in.T + 34, in.R, in.T + 60});
            return;
        }
        button(g, {in.R - 90, in.T, in.R, in.T + 26}, "All alike", false, [this] { share(); }, 13);
        const auto rows = [&](float top, Each what, int columns, float width) {
            const int k = number(choice.chair, what);
            const auto &names = parameter(k).choices;
            const float w = (width + 6) / float(columns);
            int place = 0;
            for (int i = 0; i < int(names.size()); ++i) {
                if (what == Each::Mute && !now->has(Mute(i))) continue;
                const float x = in.L + float(place % columns) * w, y = top + float(place / columns) * 32;
                button(g, {x, y, x + w - 6, y + 27}, names[std::size_t(i)].c_str(), int(plug.host.get(k)) == i, [this, k, i] { plug.give(k, i); }, 13);
                ++place;
            }
        };
        g.DrawText(label(12, faded, EAlign::Near), "Articulation", {in.L, in.T + 32, in.R, in.T + 48});
        rows(in.T + 50, Each::Articulation, 5, in.W());
        g.DrawText(label(12, faded, EAlign::Near), "In the bell", {in.L, in.T + 116, in.R, in.T + 132});
        rows(in.T + 134, Each::Mute, 5, in.W());
        const Switches s(*now);
        g.DrawText(label(12, faded, EAlign::Near), ("The green keys, " + noteName(s.first) + " to " + noteName(s.first + s.count - 1) + ", choose them too.").c_str(), {in.L, in.B - 18, in.R, in.B});
    }
    /// The articulation, the mute and the knobs of this musician, but not the level, for all the others.
    void share() {
        using namespace view;
        for (int k = 0; k < kChairs; ++k)
            for (int x = int(Each::Articulation); x < kEach && k != choice.chair; ++x) {
                const double value = plug.host.get(number(choice.chair, Each(x)));
                const auto &who = cast[std::size_t(k)];
                if (Each(x) != Each::Mute || (who && who->has(Mute(int(value))))) plug.give(number(k, Each(x)), value);
            }
    }

    void keyboard(IGraphics &g) {
        using namespace view;
        if (!now) return;
        const Switches s(*now);
        const auto black = [](int note) { const int k = note % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; };
        int low = std::min(now->lowest, s.first), high = std::max(now->highest, s.first + s.count - 1), whites = 0;
        if (black(low)) --low;
        if (black(high)) ++high;
        for (int note = low; note <= high; ++note) whites += !black(note);
        const float w = (mRECT.W() - 2 * margin) / float(whites);
        const int sounds = plug.host.band().playing(choice.chair);
        for (int pass = 0; pass < 2; ++pass) {
            int position = 0;
            for (int note = low; note <= high; ++note) {
                const bool b = black(note), speaks = note >= now->lowest && note <= now->highest;
                if (b == (pass == 1)) {
                    const float x = margin + float(position) * w;
                    const IRECT k = b ? IRECT(x - .3f * w, keysTop, x + .3f * w, keysTop + .6f * (keysBottom - keysTop)) : IRECT(x + .5f, keysTop, x + w - .5f, keysBottom);
                    const IColor &color = note == sounds || note == held ? gold : s.has(note) ? (b ? darkGreen : green) : !speaks ? (b ? line : blind) : b ? ink : ivory;
                    g.FillRoundRect(color, k, 3);
                    if (s.has(note) || speaks) keys.push_back({k, note, b});
                }
                position += !b;
            }
        }
    }
};

inline void layoutBrass(IGraphics &g, FaustVibeBrass &plug) {
    using namespace view;
    g.LoadFont("Roboto-Regular", ROBOTO_FN);
    g.AttachCornerResizer(EUIResizerMode::Scale, false);
    g.AttachPanelBackground(ground);
    g.EnableMouseOver(true);
    g.AttachPopupMenuControl(label(14, ink, EAlign::Near));
    g.AttachTextEntryControl();
    auto *main = new BrassControl({0, 0, PLUG_WIDTH, knobsTop - 4}, plug);
    g.AttachControl(main);
    const IVStyle style = DEFAULT_STYLE.WithColor(kBG, COLOR_TRANSPARENT).WithColor(kFG, off).WithColor(kPR, gold).WithColor(kFR, line).WithColor(kHL, IColor(60, 255, 255, 255))
        .WithColor(kSH, IColor(90, 0, 0, 0)).WithColor(kX1, gold).WithDrawShadows(false).WithLabelText(label(12.5f, faded).WithVAlign(EVAlign::Top)).WithValueText(label(12, ivory).WithVAlign(EVAlign::Bottom));
    // Of the musician who is chosen, then of all
    std::vector<int> rows[2];
    for (const Each x : kOwn) rows[0].push_back(number(0, x));
    for (const Whole x : kShared) rows[1].push_back(number(x));
    const float h = (PLUG_HEIGHT - 6.f - knobsTop) / 2;
    int tag = kFirstKnob;
    for (int r = 0; r < 2; ++r) {
        const float w = (PLUG_WIDTH - 2 * margin + 6) / float(rows[r].size()), top = knobsTop + float(r) * h;
        for (std::size_t i = 0; i < rows[r].size(); ++i) {
            const int k = rows[r][i];
            const std::string &name = parameter(k).name;
            g.AttachControl(new Dial({margin + float(i) * w, top + 4, margin + float(i + 1) * w - 6, top + h}, k, r ? name.c_str() : name.c_str() + 2, style, plug, main->choice), tag++);
        }
    }
}
