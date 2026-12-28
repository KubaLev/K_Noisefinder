#include "Painter.h"
#include "BinaryData.h"

namespace
{
    using juce::uint32;
    juce::CriticalSection fontLock;                       // several windows may write at the same time
    juce::Font fontOf(int size)
    {
        static const juce::String face = []
        {
            const auto all = juce::Font::findAllTypefaceNames();
            for (const char* n : { "Helvetica Neue", "Segoe UI", "Arial", "Liberation Sans", "DejaVu Sans" }) if (all.contains(n)) return juce::String(n);
            return juce::Font::getDefaultSansSerifFontName();
        }();
        return juce::Font(juce::FontOptions(face, (float) size, juce::Font::plain));
    }
    juce::String textOf(const std::string& s) { return juce::CharPointer_UTF8::isValidString(s.data(), (int) s.size()) ? juce::String::fromUTF8(s.data(), (int) s.size()) : juce::String(s.c_str()); }

    // one colour on one pixel. All pictures are solid, so only the colours are kept. a: 0 to 256
    inline void mix(uint32& p, uint32 rb, uint32 g, uint32 a) noexcept
    {
        const uint32 b = 256 - a;
        p = 0xff000000u | ((((p & 0xff00ffu) * b + rb * a) >> 8) & 0xff00ffu) | ((((p & 0xff00u) * b + g * a) >> 8) & 0xff00u);
    }
    inline void light(uint32& p, uint32 r, uint32 g, uint32 b) noexcept
    {
        const uint32 x = ((p >> 16) & 255) + r, y = ((p >> 8) & 255) + g, z = (p & 255) + b;
        p = 0xff000000u | ((x > 255 ? 255u : x) << 16) | ((y > 255 ? 255u : y) << 8) | (z > 255 ? 255u : z);
    }
    struct Ink
    {
        uint32 r, g, b, rb, gg; float a; bool add;
        explicit Ink(const NfDraw& d) : a(juce::jlimit(0.0f, 1.0f, d.a)), add(d.add)
        {
            auto c = [](float x) { return (uint32) juce::jlimit(0, 255, (int) (x * 255.0f + 0.5f)); };
            r = c(d.r); g = c(d.g); b = c(d.b); rb = (r << 16) | b; gg = g << 8;
        }
        void on(uint32& p, float cover) const noexcept
        {
            const uint32 q = (uint32) (juce::jlimit(0.0f, 1.0f, cover) * a * 256.0f + 0.5f); if (q == 0) return;
            if (add) light(p, (r * q) >> 8, (g * q) >> 8, (b * q) >> 8); else mix(p, rb, gg, q);
        }
    };
}

NfPictures::NfPictures()
{
    const std::pair<const char*, int> files[] = { { BinaryData::front_png, BinaryData::front_pngSize }, { BinaryData::front_parts_png, BinaryData::front_parts_pngSize },
                                                  { BinaryData::front_keys_png, BinaryData::front_keys_pngSize }, { BinaryData::front_lights_png, BinaryData::front_lights_pngSize } };
    for (int i = 0; i < 4; ++i)
        pic[i] = juce::SoftwareImageType().convert(juce::PNGImageFormat::loadFrom(files[i].first, (size_t) files[i].second)).convertedToFormat(juce::Image::ARGB);
}

void NfPainter::measure(const std::string& s, int size, double& w, double& h)
{
    static std::map<std::pair<int, std::string>, double> known;
    const juce::ScopedLock sl(fontLock);
    h = size;
    const auto key = std::make_pair(size, s);
    if (auto k = known.find(key); k != known.end()) { w = k->second; return; }
    if (known.size() > 4000) known.clear();
    w = known[key] = std::ceil(juce::GlyphArrangement::getStringWidth(fontOf(size), textOf(s)));
}

NfPainter::Target NfPainter::of(juce::Image& im)
{
    if (! im.isValid()) return {};
    juce::Image::BitmapData b(im, juce::Image::BitmapData::readWrite);
    return { reinterpret_cast<uint32*>(b.data), im.getWidth(), im.getHeight(), b.lineStride / 4 };      // a software picture stays where it is
}

bool NfPainter::paint(std::vector<NfDraw>& list, int w, int h)
{
    if (w < 1 || h < 1) return false;
    const bool fresh = ! front.isValid() || front.getWidth() != w || front.getHeight() != h;
    if (! fresh && list == last) return false;
    if (fresh || front.getReferenceCount() > 1) front = juce::Image(juce::Image::ARGB, w, h, true, juce::SoftwareImageType());      // the window may still be showing the old one
    auto t = of(front);
    for (const auto& d : list)
    {
        if (d.what == 'n') { if (d.im == 8) small = juce::Image(juce::Image::ARGB, juce::jlimit(1, 4096, (int) d.v[0]), juce::jlimit(1, 4096, (int) d.v[1]), true, juce::SoftwareImageType()); continue; }
        if (d.on == 8) { if (small.isValid()) { auto q = of(small); one(d, q, small); } }
        else one(d, t, front);
    }
    last.swap(list);
    return true;
}

void NfPainter::one(const NfDraw& d, Target& t, juce::Image& im)
{
    const float* v = d.v;
    if (d.what == 'b')
    {
        if (d.im == 8) { if (small.isValid()) { auto q = of(small); blit(d, t, q); } }
        else if (d.im >= 0 && d.im < 4) { auto q = of(art->pic[d.im]); blit(d, t, q); }
        return;
    }
    if (d.what == 's')
    {
        const juce::ScopedLock sl(fontLock);
        juce::Graphics g(im); const auto f = fontOf(d.size); g.setFont(f); g.setColour(juce::Colour::fromFloatRGBA(d.r, d.g, d.b, juce::jlimit(0.0f, 1.0f, d.a)));
        g.drawSingleLineText(textOf(d.text), juce::roundToInt(std::floor(v[0])), juce::roundToInt(std::floor(v[1]) + f.getAscent()));
        return;
    }
    const Ink ink(d); if (ink.a <= 0) return;
    // the part of the picture this can touch
    auto area = [&](float x0, float y0, float x1, float y1, auto&& cover)
    {
        const int ax = juce::jlimit(0, t.w, (int) std::floor(x0) - 1), bx = juce::jlimit(0, t.w, (int) std::ceil(x1) + 2), ay = juce::jlimit(0, t.h, (int) std::floor(y0) - 1), by = juce::jlimit(0, t.h, (int) std::ceil(y1) + 2);
        for (int y = ay; y < by; ++y) { auto* p = t.px + (size_t) y * (size_t) t.line; for (int x = ax; x < bx; ++x) { const float c = cover((float) x, (float) y); if (c > 0) ink.on(p[x], c); } }
    };
    auto line = [&](float x0, float y0, float x1, float y1)
    {
        const float dx = x1 - x0, dy = y1 - y0, len = dx * dx + dy * dy;
        auto near = [&](float x, float y) { const float k = len > 0 ? juce::jlimit(0.0f, 1.0f, ((x - x0) * dx + (y - y0) * dy) / len) : 0.0f; const float ex = x - x0 - k * dx, ey = y - y0 - k * dy; return 1.0f - std::sqrt(ex * ex + ey * ey); };
        if (len > 900 && std::abs(dx) > 8 && std::abs(dy) > 8)       // long and slanted: in pieces, so little is looked at in vain
        {
            const int n = 1 + (int) (std::sqrt(len) / 24);
            for (int i = 0; i < n; ++i)
            {
                const float a0 = (float) i / (float) n, a1 = (float) (i + 1) / (float) n;
                const float xa = x0 + dx * a0, xb = x0 + dx * a1, ya = y0 + dy * a0, yb = y0 + dy * a1;
                area(juce::jmin(xa, xb), juce::jmin(ya, yb), juce::jmax(xa, xb), juce::jmax(ya, yb), [&](float x, float y)
                     { const float k = ((x - x0) * dx + (y - y0) * dy) / len; return (i > 0 && k < a0) || (i < n - 1 && k >= a1) ? 0.0f : near(x, y); });
            }
        }
        else area(juce::jmin(x0, x1), juce::jmin(y0, y1), juce::jmax(x0, x1), juce::jmax(y0, y1), near);
    };
    if (d.what == 'r')
    {
        const int x = (int) std::floor(v[0]), y = (int) std::floor(v[1]), w = (int) std::floor(v[2]), h = (int) std::floor(v[3]);
        const int ax = juce::jlimit(0, t.w, x), bx = juce::jlimit(0, t.w, x + w), ay = juce::jlimit(0, t.h, y), by = juce::jlimit(0, t.h, y + h);
        for (int r = ay; r < by; ++r) { auto* p = t.px + (size_t) r * (size_t) t.line; for (int c = ax; c < bx; ++c) ink.on(p[c], 1.0f); }
    }
    else if (d.what == 'c' || d.what == 'o')
    {
        const float r = juce::jmax(0.0f, v[2]); const bool full = d.what == 'c';
        area(v[0] - r, v[1] - r, v[0] + r, v[1] + r, [&](float x, float y) { const float e = std::hypot(x - v[0], y - v[1]); return full ? r - e + 0.5f : 1.0f - std::abs(e - r); });
    }
    else if (d.what == 'l') line(v[0], v[1], v[2], v[3]);
    else if (d.what == 'a')
    {
        const int n = juce::jlimit(1, 200, (int) (std::abs(v[4] - v[3]) * v[2] / 3) + 1);
        for (int i = 0; i < n; ++i) { const float a = v[3] + (v[4] - v[3]) * (float) i / (float) n, b = v[3] + (v[4] - v[3]) * (float) (i + 1) / (float) n; line(v[0] + v[2] * std::sin(a), v[1] - v[2] * std::cos(a), v[0] + v[2] * std::sin(b), v[1] - v[2] * std::cos(b)); }
    }
    else if (d.what == 't')
    {
        const float turn = (v[2] - v[0]) * (v[5] - v[1]) - (v[4] - v[0]) * (v[3] - v[1]); if (std::abs(turn) < 0.01f) return;
        const float s = turn > 0 ? 1.0f : -1.0f;
        auto side = [&](int i, int k, float x, float y) { const float ex = v[k] - v[i], ey = v[k + 1] - v[i + 1]; return s * (ex * (y - v[i + 1]) - ey * (x - v[i])) / juce::jmax(0.001f, std::hypot(ex, ey)); };
        area(juce::jmin(v[0], v[2], v[4]), juce::jmin(v[1], v[3], v[5]), juce::jmax(v[0], v[2], v[4]), juce::jmax(v[1], v[3], v[5]),
             [&](float x, float y) { return juce::jmin(side(0, 2, x, y), side(2, 4, x, y), side(4, 0, x, y)) + 0.5f; });
    }
}

// a piece of one picture onto another, larger or smaller where needed
void NfPainter::blit(const NfDraw& d, Target& t, Target& s)
{
    const float* v = d.v; const float sx = v[0], sy = v[1], sw = v[2], sh = v[3];
    const int x0 = (int) std::floor(v[4]), y0 = (int) std::floor(v[5]), w = (int) std::floor(v[6]), h = (int) std::floor(v[7]);
    if (w < 1 || h < 1 || sw <= 0 || sh <= 0 || s.px == nullptr || t.px == s.px) return;
    const uint32 a = (uint32) (juce::jlimit(0.0f, 1.0f, d.a) * 256.0f + 0.5f); if (a == 0) return;
    const int ax = juce::jmax(0, x0), bx = juce::jmin(t.w, x0 + w), ay = juce::jmax(0, y0), by = juce::jmin(t.h, y0 + h); if (ax >= bx || ay >= by) return;
    auto put = [&](uint32& p, uint32 q)
    {
        if (d.add) { if ((q & 0xffffff) != 0) light(p, (((q >> 16) & 255) * a) >> 8, (((q >> 8) & 255) * a) >> 8, ((q & 255) * a) >> 8); return; }
        const uint32 b = 256 - ((((q >> 24) + ((q >> 31) & 1)) * a) >> 8);
        p = 0xff000000u | (((((p & 0xff00ffu) * b) >> 8) & 0xff00ffu) + ((((q & 0xff00ffu) * a) >> 8) & 0xff00ffu)) | (((((p & 0xff00u) * b) >> 8) & 0xff00u) + ((((q & 0xff00u) * a) >> 8) & 0xff00u));
    };
    if (sw == (float) w && sh == (float) h && sx == std::floor(sx) && sy == std::floor(sy))
    {
        const int ox = (int) sx - x0, oy = (int) sy - y0;
        for (int y = ay; y < by; ++y)
        {
            const int yy = y + oy; if (yy < 0 || yy >= s.h) continue;
            auto* p = t.px + (size_t) y * (size_t) t.line; auto* q = s.px + (size_t) yy * (size_t) s.line; const int a0 = juce::jmax(ax, -ox), b0 = juce::jmin(bx, s.w - ox);
            for (int x = a0; x < b0; ++x) put(p[x], q[x + ox]);
        }
        return;
    }
    const float kx = sw / (float) w, ky = sh / (float) h;
    const float lx = juce::jlimit(0.0f, (float) s.w - 1, std::floor(sx)), hx = juce::jlimit(0.0f, (float) s.w - 1, std::ceil(sx + sw) - 1), ly = juce::jlimit(0.0f, (float) s.h - 1, std::floor(sy)), hy = juce::jlimit(0.0f, (float) s.h - 1, std::ceil(sy + sh) - 1);
    for (int y = ay; y < by; ++y)
    {
        const float fy = juce::jlimit(ly, hy, sy + ((float) (y - y0) + 0.5f) * ky - 0.5f); const int iy = (int) fy; const uint32 wy = (uint32) ((fy - (float) iy) * 256.0f);
        const auto* q0 = s.px + (size_t) iy * (size_t) s.line; const auto* q1 = iy < (int) hy ? q0 + s.line : q0; auto* p = t.px + (size_t) y * (size_t) t.line;
        for (int x = ax; x < bx; ++x)
        {
            const float fx = juce::jlimit(lx, hx, sx + ((float) (x - x0) + 0.5f) * kx - 0.5f); const int ix = (int) fx; const uint32 wx = (uint32) ((fx - (float) ix) * 256.0f); const int n = ix < (int) hx ? 1 : 0;
            auto two = [](uint32 c, uint32 e, uint32 k)       // c and e, k/256 of the way
            {
                const uint32 rb = (((c & 0xff00ffu) * (256 - k) + (e & 0xff00ffu) * k) >> 8) & 0xff00ffu, ag = ((((c >> 8) & 0xff00ffu) * (256 - k) + ((e >> 8) & 0xff00ffu) * k)) & 0xff00ff00u;
                return rb | ag;
            };
            put(p[x], two(two(q0[ix], q0[ix + n], wx), two(q1[ix], q1[ix + n], wx), wy));
        }
    }
}
