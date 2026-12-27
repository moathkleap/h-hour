// Arabic text for renderers that draw one glyph after another from the left: joins letters into
// their contextual forms (Unicode Presentation Forms-B) and puts right-to-left text in visual order.
#pragma once
#include <algorithm>
#include <string>
#include <vector>

namespace arabic {

inline std::vector<int> decode(const std::string& s) {
    std::vector<int> out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        int cp = n == 1 ? c : c & (0xFF >> (n + 1));
        for (int k = 1; k < n && i + static_cast<size_t>(k) < s.size(); ++k) cp = (cp << 6) | (static_cast<unsigned char>(s[i + static_cast<size_t>(k)]) & 0x3F);
        out.push_back(cp);
        i += static_cast<size_t>(n);
    }
    return out;
}

inline std::string encode(const std::vector<int>& cps) {
    std::string s;
    for (int c : cps) {
        if (c < 0x80) s += static_cast<char>(c);
        else if (c < 0x800) { s += static_cast<char>(0xC0 | (c >> 6)); s += static_cast<char>(0x80 | (c & 63)); }
        else { s += static_cast<char>(0xE0 | (c >> 12)); s += static_cast<char>(0x80 | ((c >> 6) & 63)); s += static_cast<char>(0x80 | (c & 63)); }
    }
    return s;
}

// First presentation form (isolated) and number of forms, for U+0621..U+064A.
struct Form { int first, count; };
inline Form form(int c) {
    static const Form k[] = {
        {0xFE80, 1}, {0xFE81, 2}, {0xFE83, 2}, {0xFE85, 2}, {0xFE87, 2}, {0xFE89, 4}, {0xFE8D, 2}, {0xFE8F, 4},  // hamza .. beh
        {0xFE93, 2}, {0xFE95, 4}, {0xFE99, 4}, {0xFE9D, 4}, {0xFEA1, 4}, {0xFEA5, 4}, {0xFEA9, 2}, {0xFEAB, 2},  // teh marbuta .. thal
        {0xFEAD, 2}, {0xFEAF, 2}, {0xFEB1, 4}, {0xFEB5, 4}, {0xFEB9, 4}, {0xFEBD, 4}, {0xFEC1, 4}, {0xFEC5, 4},  // reh .. zah
        {0xFEC9, 4}, {0xFECD, 4}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0x0640, 0},                            // ain, ghain, .., tatweel
        {0xFED1, 4}, {0xFED5, 4}, {0xFED9, 4}, {0xFEDD, 4}, {0xFEE1, 4}, {0xFEE5, 4}, {0xFEE9, 4}, {0xFEED, 2},  // feh .. waw
        {0xFEEF, 2}, {0xFEF1, 4}};                                                                               // alef maksura, yeh
    return c >= 0x0621 && c <= 0x064A ? k[c - 0x0621] : Form{0, 0};
}
inline bool isMark(int c) { return c >= 0x064B && c <= 0x0652; }
inline bool isLetter(int c) { return form(c).first != 0; }
inline bool joinsBack(int c) { return form(c).count >= 2 || c == 0x0640; }      // connects to the letter before it
inline bool joinsForward(int c) { return form(c).count == 4 || c == 0x0640; }  // connects to the letter after it

inline std::vector<int> shape(const std::vector<int>& in) {
    std::vector<int> text, out;
    for (int c : in) if (!isMark(c)) text.push_back(c);
    for (size_t i = 0; i < text.size(); ++i) {
        const int c = text[i];
        const Form f = form(c);
        if (f.count == 0) { out.push_back(c); continue; }
        const bool before = i > 0 && joinsForward(text[i - 1]) && joinsBack(c);
        if (c == 0x0644 && i + 1 < text.size()) {  // lam + alef is one glyph
            const int a = text[i + 1];
            const int lig = a == 0x0622 ? 0xFEF5 : a == 0x0623 ? 0xFEF7 : a == 0x0625 ? 0xFEF9 : a == 0x0627 ? 0xFEFB : 0;
            if (lig) { out.push_back(lig + (before ? 1 : 0)); ++i; continue; }
        }
        const bool after = i + 1 < text.size() && joinsForward(c) && joinsBack(text[i + 1]);
        out.push_back(f.first + (before && after ? 3 : after ? 2 : before ? 1 : 0));
    }
    return out;
}

inline bool hasArabic(const std::vector<int>& t) { return std::any_of(t.begin(), t.end(), isLetter); }

// Shaped text in left-to-right drawing order. Text without Arabic letters is returned unchanged.
inline std::string visual(const std::string& s) {
    const std::vector<int> raw = decode(s);
    if (!hasArabic(raw)) return s;
    std::vector<int> t = shape(raw);
    const auto strong = [](int c) {  // 1 right-to-left, 2 left-to-right, 0 neutral
        if ((c >= 0x0600 && c <= 0x06FF) || (c >= 0xFE70 && c <= 0xFEFF)) return 1;
        return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ? 2 : 0;
    };
    std::vector<int> dir(t.size());
    for (size_t i = 0; i < t.size(); ++i) {
        dir[i] = strong(t[i]);
        if (dir[i]) continue;
        size_t j = i;
        while (j < t.size() && !strong(t[j])) ++j;
        const bool ltr = i > 0 && dir[i - 1] == 2 && j < t.size() && strong(t[j]) == 2;  // inside a number or a Latin phrase
        const bool list = std::find(t.begin() + static_cast<long>(i), t.begin() + static_cast<long>(j), 0x00B7) != t.begin() + static_cast<long>(j);  // "a · b" keeps its items in reading order
        const bool sign = j < t.size() && strong(t[j]) == 2 && (t[j - 1] == '+' || t[j - 1] == '-');  // stays with its number
        for (; i < j; ++i) dir[i] = (ltr && !list) || (sign && i + 1 == j) ? 2 : 1;
        --i;
    }
    std::vector<int> out;
    for (size_t end = t.size(); end > 0;) {
        size_t begin = end;
        while (begin > 0 && dir[begin - 1] == dir[end - 1]) --begin;
        if (dir[end - 1] == 2) out.insert(out.end(), t.begin() + static_cast<std::ptrdiff_t>(begin), t.begin() + static_cast<std::ptrdiff_t>(end));
        else for (size_t i = end; i-- > begin;) out.push_back(t[i] == '(' ? ')' : t[i] == ')' ? '(' : t[i]);
        end = begin;
    }
    return encode(out);
}

}  // namespace arabic
