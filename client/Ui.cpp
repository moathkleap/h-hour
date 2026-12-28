#include "Ui.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>
#include "Arabic.h"
#include "Device.h"

void Ui::begin(Input& in) {
    in_ = &in;
    const float high = static_cast<float>(GetScreenHeight()), wide = static_cast<float>(GetScreenWidth()) - (in.touch ? cutLeft + cutRight : 0);
    h_ = !in.touch ? 900 : std::max(std::clamp(high / dotsPerInch * 210, 560.0f, 720.0f), 1040 * high / wide);  // a button of 46 is about 5.5 mm high on a phone, and never fewer than 1040 across
    s_ = high / h_;
    w_ = wide / s_;
    in.slack = 13 * s_;
    captured_ = false;
    in.widgets.clear();
}

Rectangle Ui::px(Rectangle r) const {
    const float x = rtl ? w_ - r.x - r.width : r.x;
    return {std::round(x * s_ + left()), std::round(r.y * s_), std::round(r.width * s_), std::round(r.height * s_)};
}

namespace {
// One font out of two: digits and Latin letters from the first, Arabic letters from the second, on one line.
Font joined(int px, std::vector<int>& latin, std::vector<int>& letters, const std::vector<std::string>& latinFiles, const std::vector<std::string>& arabicFiles) {
    const auto glyphs = [](const std::vector<std::string>& files, int size, std::vector<int>& cps) {
        GlyphInfo* g = nullptr;
        for (const std::string& name : files) {
            int bytes = 0;
            if (!FileExists(name.c_str())) continue;
            unsigned char* data = LoadFileData(name.c_str(), &bytes);
            if (data) g = LoadFontData(data, bytes, size, cps.data(), static_cast<int>(cps.size()), FONT_DEFAULT);
            UnloadFileData(data);
            if (g) break;
        }
        return g;
    };
    const auto foot = [](const GlyphInfo* g, const std::vector<int>& cps, int c) {  // the line the letters stand on, by one that stands on it
        const size_t i = static_cast<size_t>(std::find(cps.begin(), cps.end(), c) - cps.begin());
        return i < cps.size() ? g[i].offsetY + g[i].image.height : 0;
    };
    GlyphInfo* a = glyphs(latinFiles, px, latin);
    GlyphInfo* b = glyphs(arabicFiles, static_cast<int>(std::round(static_cast<float>(px) * 1.32f)), letters);  // its letters are small for their size
    if (!a || !b) { UnloadFontData(a, a ? static_cast<int>(latin.size()) : 0); UnloadFontData(b, b ? static_cast<int>(letters.size()) : 0); return Font{}; }
    const int shift = foot(a, latin, 'H') - foot(b, letters, 0xFE8D);
    Font f{};
    f.baseSize = px;
    f.glyphCount = static_cast<int>(latin.size() + letters.size());
    f.glyphPadding = 4;
    f.glyphs = static_cast<GlyphInfo*>(MemAlloc(static_cast<unsigned>(static_cast<size_t>(f.glyphCount) * sizeof(GlyphInfo))));
    std::copy(a, a + latin.size(), f.glyphs);
    for (size_t i = 0; i < letters.size(); ++i) { f.glyphs[latin.size() + i] = b[i]; f.glyphs[latin.size() + i].offsetY += shift; }
    MemFree(a);
    MemFree(b);
    const Image atlas = GenImageFontAtlas(f.glyphs, &f.recs, f.glyphCount, px, f.glyphPadding, 0);
    f.texture = LoadTextureFromImage(atlas);
    UnloadImage(atlas);
    return f;
}
}  // namespace

const Font& Ui::font(int px, bool bold) {
    const int key = px * 2 + bold;
    if (const auto it = fonts_.find(key); it != fonts_.end()) return it->second;
    std::vector<int> latin, letters;
    for (int c = 32; c < 127; ++c) latin.push_back(c);
    for (int c : {0xB7, 0xD7, 0x2013, 0x2026}) latin.push_back(c);
    for (int c : {0x060C, 0x061B, 0x061F, 0x0640}) letters.push_back(c);
    for (int c = 0xFE80; c <= 0xFEFC; ++c) letters.push_back(c);
    Font f{};
    if (const std::vector<std::string> second = device::latinFonts(bold); second.empty()) {
        letters.insert(letters.begin(), latin.begin(), latin.end());
        for (const std::string& name : device::fonts(bold)) {
            if (!FileExists(name.c_str())) continue;
            f = LoadFontEx(name.c_str(), px, letters.data(), static_cast<int>(letters.size()));
            if (f.texture.id) break;
        }
    } else f = joined(px, latin, letters, second, device::fonts(bold));
    if (!f.texture.id) f = GetFontDefault();
    SetTextureFilter(f.texture, TEXTURE_FILTER_BILINEAR);
    return fonts_[key] = f;
}

float Ui::width(const std::string& s, float size, bool bold) {
    const int p = std::max(8, static_cast<int>(std::round(size * s_)));
    return MeasureTextEx(font(p, bold), arabic::visual(s).c_str(), static_cast<float>(p), 0).x / s_;
}

std::vector<std::string> Ui::lines(const std::string& s, float size, float wide, bool bold) {
    std::vector<std::string> out(1);
    for (size_t from = 0; from < s.size();) {
        const size_t end = std::min(s.find(' ', from), s.size());
        const std::string word = s.substr(from, end - from), longer = out.back().empty() ? word : out.back() + " " + word;
        if (!out.back().empty() && width(longer, size, bold) > wide) out.push_back(word);
        else out.back() = longer;
        from = end + 1;
    }
    return out;
}

float Ui::paragraph(const std::string& s, float x, float y, float size, Color c, float wide, bool bold) {
    const float y0 = y;
    for (const std::string& l : lines(s, size, wide, bold)) { label(l, x, y, size, c, Start, bold); y += size * 1.42f; }
    return y - y0;
}

void Ui::star(float x, float y, float r, bool lit) {
    const Vector2 c{(rtl ? w_ - x : x) * s_ + left(), y * s_};
    const auto corner = [&](int i, float grow) { const float a = -PI / 2 + PI / 5 * static_cast<float>(i), k = (i % 2 ? r * 0.44f : r) * s_ + grow; return Vector2{c.x + std::cos(a) * k, c.y + std::sin(a) * k}; };
    for (const auto& [grow, fill] : {std::pair<float, Color>{1.6f * s_, lit ? Color{70, 48, 12, 255} : Color{96, 104, 114, 255}}, {0, lit ? theme::gold : Color{30, 35, 42, 255}}})
        for (int i = 0; i < 10; ++i) DrawTriangle(c, corner(i + 1, grow), corner(i, grow), fill);
}

float Ui::label(const std::string& s, float x, float y, float size, Color c, Align a, bool bold) {
    const int p = std::max(8, static_cast<int>(std::round(size * s_)));
    const Font& f = font(p, bold);
    const std::string v = arabic::visual(s);
    const float wide = MeasureTextEx(f, v.c_str(), static_cast<float>(p), 0).x;
    float at = (rtl ? w_ - x : x) * s_ + left();
    if (a == Centre) at -= wide / 2;
    else if ((a == End) != rtl) at -= wide;
    DrawTextEx(f, v.c_str(), {std::round(at), std::round(y * s_)}, static_cast<float>(p), 0, c);
    return wide / s_;
}

void Ui::labelPx(const std::string& s, float x, float y, float size, Color c, bool bold, Color shadow) {
    const int p = std::max(8, static_cast<int>(std::round(size * s_)));
    const Font& f = font(p, bold);
    const std::string v = arabic::visual(s);
    const Vector2 m = MeasureTextEx(f, v.c_str(), static_cast<float>(p), 0), at{std::round(x - m.x / 2), std::round(y - m.y / 2)};
    for (const Vector2 o : {Vector2{-1, 0}, Vector2{1, 0}, Vector2{0, -1}, Vector2{0, 1}, Vector2{1, 2}}) DrawTextEx(f, v.c_str(), {at.x + o.x, at.y + o.y}, static_cast<float>(p), 0, shadow);
    DrawTextEx(f, v.c_str(), at, static_cast<float>(p), 0, c);
}

void Ui::box(Rectangle r, Color fill, Color edge) {
    const Rectangle p = px(r);
    DrawRectangleRec(p, fill);
    DrawRectangleLinesEx(p, std::max(1.0f, s_), edge);
}

void Ui::panel(Rectangle r, bool accent) {
    capture(r);
    const Rectangle p = px(r);
    const float u = std::max(1.0f, std::round(s_));
    DrawRectangleRec({p.x - u, p.y - u, p.width + 2 * u, p.height + 2 * u}, {4, 6, 8, 235});
    DrawRectangleGradientV(static_cast<int>(p.x), static_cast<int>(p.y), static_cast<int>(p.width), static_cast<int>(p.height), {39, 45, 53, 246}, {17, 20, 25, 250});
    // Brushed metal: faint horizontal lines.
    for (float y = p.y + 3 * u; y < p.y + p.height; y += 3 * u) DrawRectangleRec({p.x, y, p.width, u}, {255, 255, 255, 4});
    DrawRectangleRec({p.x, p.y, p.width, u}, {120, 132, 146, 150});
    DrawRectangleRec({p.x, p.y, u, p.height}, {96, 106, 118, 80});
    DrawRectangleLinesEx(p, u, accent ? Color{128, 104, 58, 210} : Color{70, 78, 88, 210});
    if (!accent) return;
    const float n = 13 * s_, t = std::max(2.0f, 2.2f * s_);  // gold corner brackets
    for (const Vector2 c : {Vector2{0, 0}, Vector2{1, 0}, Vector2{0, 1}, Vector2{1, 1}}) {
        const float x = c.x > 0 ? p.x + p.width : p.x, y = c.y > 0 ? p.y + p.height : p.y;
        DrawRectangleRec({c.x > 0 ? x - n : x, c.y > 0 ? y - t : y, n, t}, theme::gold);
        DrawRectangleRec({c.x > 0 ? x - t : x, c.y > 0 ? y - n : y, t, n}, theme::gold);
    }
}

void Ui::bar(Rectangle r, float part, Color c) {
    const Rectangle p = px(r);
    part = std::clamp(part, 0.0f, 1.0f);
    DrawRectangleRec(p, {6, 8, 11, 230});
    Rectangle f{p.x + 1, p.y + 1, (p.width - 2) * part, p.height - 2};
    if (rtl) f.x = p.x + p.width - 1 - f.width;
    DrawRectangleGradientV(static_cast<int>(f.x), static_cast<int>(f.y), static_cast<int>(std::ceil(f.width)), static_cast<int>(f.height), c,
                           {static_cast<unsigned char>(c.r * 0.6f), static_cast<unsigned char>(c.g * 0.6f), static_cast<unsigned char>(c.b * 0.6f), c.a});
}

void Ui::image(const Texture2D& t, Rectangle r, Color tint) {
    // Render textures are stored upside down; the map textures are not. Callers pass render textures.
    DrawTexturePro(t, {0, 0, static_cast<float>(t.width), -static_cast<float>(t.height)}, px(r), {0, 0}, 0, tint);
}

bool Ui::hot(const std::string& name, Rectangle r) {
    in_->widgets[name] = px(r);
    return over(r);
}

bool Ui::button(const std::string& name, const std::string& caption, Rectangle r, float size, bool on) {
    const bool hover = hot(name, r), held = hover && in_->down(Input::Left);
    capture(r);
    const Rectangle p = px(r);
    const Color top = on ? Color{36, 78, 116, 255} : hover ? Color{58, 68, 80, 255} : Color{44, 51, 60, 255};
    const Color bottom = on ? Color{18, 44, 70, 255} : hover ? Color{32, 39, 47, 255} : Color{23, 27, 33, 255};
    DrawRectangleGradientV(static_cast<int>(p.x), static_cast<int>(p.y), static_cast<int>(p.width), static_cast<int>(p.height), held ? bottom : top, held ? top : bottom);
    DrawRectangleLinesEx(p, std::max(1.0f, std::round(s_)), on ? theme::blue : hover ? theme::gold : theme::goldDim);
    label(caption, r.x + r.width / 2, r.y + (r.height - size) / 2 - size * 0.14f, size, on ? WHITE : hover ? Color{255, 236, 196, 255} : theme::text, Centre, true);
    const bool hit = hover && in_->pressed(Input::Left);
    presses += hit;
    return hit;
}
bool Ui::field(const std::string& name, Rectangle r, std::string& value, size_t letters, const std::string& hint, const std::string& title, bool plain) {
    const bool hover = hot(name, r);
    capture(r);
    if (in_->pressed(Input::Left)) { if (hover) focus = name; else if (focus == name) focus.clear(); }
    if (device::kPhone) {
        if (focus == name) { device::ask(title.empty() ? hint : title, value, static_cast<int>(letters), plain); asking_ = name; focus.clear(); }
        if (std::string s; asking_ == name && device::takeAnswer(s)) {
            value.clear();
            size_t n = 0;
            for (const char c : s) { n += (c & 0xC0) != 0x80; if (n <= letters && static_cast<unsigned char>(c) >= 0x20) value += c; }
            asking_.clear();
        }
    }
    const bool here = focus == name;
    const auto count = [&] { size_t n = 0; for (const char c : value) n += (c & 0xC0) != 0x80; return n; };
    if (here) {
        for (size_t i = 0; i < in_->typed.size();) {  // whole letters only
            size_t n = 1;
            while (i + n < in_->typed.size() && (in_->typed[i + n] & 0xC0) == 0x80) ++n;
            if (static_cast<unsigned char>(in_->typed[i]) >= 0x20 && count() < letters) value.append(in_->typed, i, n);
            i += n;
        }
        if (in_->erase && !value.empty()) { while (value.size() > 1 && (value.back() & 0xC0) == 0x80) value.pop_back(); value.pop_back(); }
    }
    box(r, {14, 18, 23, 255}, here ? theme::blue : hover ? theme::gold : theme::goldDim);
    const float size = std::min(22.0f, r.height * 0.5f), y = r.y + (r.height - size) / 2 - size * 0.14f, mid = r.x + r.width / 2;
    if (value.empty() && !here) label(hint, mid, y, size * 0.78f, theme::dim, Centre);
    const float wide = label(value, mid, y, size, theme::text, Centre, true);
    if (here && std::fmod(GetTime(), 1.0) < 0.55) {  // the cursor stands where the next letter will appear
        const Rectangle p = px(r);
        const bool leftward = !value.empty() && static_cast<unsigned char>(value[value.size() > 1 ? value.size() - 2 : 0]) >= 0xD8 && static_cast<unsigned char>(value[value.size() > 1 ? value.size() - 2 : 0]) <= 0xDB;
        const float x = p.x + p.width / 2 + (leftward ? -1.0f : 1.0f) * (wide / 2 + 3) * s_;
        DrawRectangleRec({x, p.y + p.height * 0.22f, std::max(1.0f, 2 * s_), p.height * 0.56f}, theme::blue);
    }
    return here && in_->keyPressed(KEY_ENTER);
}
bool Ui::slider(const std::string& name, const std::string& caption, Rectangle r, float& value) {
    const bool hover = hot(name, r);
    capture(r);
    box(r, {20, 25, 31, 255}, hover ? theme::gold : theme::goldDim);
    label(caption, r.x + 14, r.y + r.height / 2 - 13, 17, theme::text, Start, true);
    const Rectangle track{r.x + r.width * 0.48f, r.y + r.height / 2 - 4, r.width * 0.36f, 8}, p = px(track);
    bar(track, value, theme::blue);
    DrawCircleV({rtl ? p.x + p.width * (1 - value) : p.x + p.width * value, p.y + p.height / 2}, 8 * s_, hover ? theme::gold : theme::text);
    label(std::to_string(static_cast<int>(value * 100 + 0.5f)), r.x + r.width - 12, r.y + r.height / 2 - 12, 15, theme::dim, End);
    if (!hover || !in_->down(Input::Left)) return false;
    const float at = std::clamp((in_->mouse.x - p.x) / p.width, 0.0f, 1.0f);
    value = std::round((rtl ? 1 - at : at) * 20) / 20;
    return true;
}
