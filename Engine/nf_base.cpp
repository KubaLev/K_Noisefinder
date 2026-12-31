#include "nf_base.h"
#include <cctype>
#include <cstdio>
#include <mutex>
#include <chrono>

// the ordering of the fft's results, from WDL's eel_fft.h (Cockos, see its licence there): only the two tables' worth of code we need
static void reorder(int bits, WDL_FFT_COMPLEX* d, WDL_FFT_COMPLEX* tmp, bool fwd)      // tmp: room for 32768
{
    const int n = 1 << bits; const int* t = WDL_fft_permute_tab(n);
    if (!t) return;
    std::memcpy(tmp, d, sizeof(WDL_FFT_COMPLEX) * (size_t) n);
    if (fwd) for (int i = 0; i < n; ++i) d[i] = tmp[t[i]];
    else     for (int i = 0; i < n; ++i) d[t[i]] = tmp[i];
}

NfBase::NfBase(long mem, long gmem) : memN(mem), gmemN(gmem), ordering(2 * 32768)
{
    static std::once_flag once; std::call_once(once, [] { WDL_fft_init(); });
    M = (double*) std::calloc((size_t) mem, sizeof(double));      // calloc: untouched pages cost nothing
    G = (double*) std::calloc((size_t) gmem, sizeof(double));
    if (!M || !G) { std::free(M); std::free(G); throw std::bad_alloc(); }
    seed((uint32_t) std::chrono::high_resolution_clock::now().time_since_epoch().count() ^ (uint32_t) (uintptr_t) this);
}
NfBase::~NfBase() { std::free(M); std::free(G); }

void NfBase::seed(uint32_t s)
{
    mt[0] = s;
    for (int i = 1; i < 624; ++i) mt[i] = 1812433253U * (mt[i - 1] ^ (mt[i - 1] >> 30)) + (uint32_t) i;
    mti = 624;
}
static float small(double v) { const float f = (float) v; return std::fabs(f) < 1.17549435e-38f ? 0.0f : f; }   // REAPER saves the tiniest numbers as 0
uint32_t NfBase::rnd32()                                          // Mersenne Twister, as in REAPER
{
    if (mti >= 624)
    {
        for (int k = 0; k < 624; ++k)
        { uint32_t y = (mt[k] & 0x80000000U) | (mt[(k + 1) % 624] & 0x7fffffffU); mt[k] = mt[(k + 397) % 624] ^ (y >> 1) ^ ((y & 1U) ? 0x9908b0dfU : 0U); }
        mti = 0;
    }
    uint32_t y = mt[mti++];
    y ^= y >> 11; y ^= (y << 7) & 0x9d2c5680U; y ^= (y << 15) & 0xefc60000U; y ^= y >> 18;
    return y;
}
double NfBase::f_rand(double m) { double x = std::floor(m); if (x < 1.0) x = 1.0; return rnd32() * (1.0 / (double) 0xFFFFFFFF) * x; }   // REAPER's rand counts in whole numbers: rand(1.2) goes to 1

double NfBase::f_memset(double d, double v, double n)
{
    long a = (long) (d + 0.0001), k = (long) (n + 0.0001);
    if (a < 0) { k += a; a = 0; }
    if (a >= memN || k <= 0) { return d; }
    if (k > memN - a) { ++outOfRange; k = memN - a; }
    for (long i = 0; i < k; ++i) M[a + i] = v;
    return d;
}
double NfBase::f_memcpy(double d, double s, double n)
{
    long a = (long) (d + 0.0001), c = (long) (s + 0.0001), k = (long) (n + 0.0001);
    if (k <= 0) return d;
    if (a < 0 || c < 0 || a >= memN || c >= memN) { ++outOfRange; return d; }
    long m = memN - (a > c ? a : c); if (k > m) { ++outOfRange; k = m; }
    std::memmove(M + a, M + c, (size_t) k * sizeof(double));
    return d;
}
double NfBase::fftx(int dir, double s, double len)
{
    const long o = (long) (s + 0.0001); long l = (long) (len + 0.0001); int bits = 0;
    while (l > 1 && bits < 15) { ++bits; l >>= 1; }
    if (bits < ((dir & 4) ? 3 : 4)) return s;
    const long n = 1L << bits;
    if (o < 0 || o + 2 * n > memN || o / BLOCK != (o + 2 * n - 1) / BLOCK) { ++outOfRange; return s; }
    auto* p = (WDL_FFT_COMPLEX*) (M + o);
    if (dir & 4) reorder(bits, p, (WDL_FFT_COMPLEX*) ordering.data(), dir == 4); else WDL_fft(p, (int) n, dir);
    return s;
}
double NfBase::f_fft(double a, double n) { return fftx(0, a, n); }
double NfBase::f_ifft(double a, double n) { return fftx(1, a, n); }
double NfBase::f_fft_permute(double a, double n) { return fftx(4, a, n); }
double NfBase::f_fft_ipermute(double a, double n) { return fftx(5, a, n); }
double NfBase::f_convolve_c(double d, double s, double len)
{
    const long a = (long) (d + 0.0001), c = (long) (s + 0.0001), n = (long) (len + 0.0001) * 2;
    if (n < 1 || n > BLOCK || a < 0 || c < 0 || a >= memN || c >= memN || (a & (BLOCK - 1)) + n > BLOCK || (c & (BLOCK - 1)) + n > BLOCK) { if (n > 0) ++outOfRange; return d; }
    WDL_fft_complexmul((WDL_FFT_COMPLEX*) (M + a), (WDL_FFT_COMPLEX*) (M + c), (int) ((n / 2) & ~1L));
    return d;
}
double NfBase::f_sliderchange(double m) { if (m > 0) slidersTouched |= (uint64_t) m; return m; }
double NfBase::f_midirecv(double& o, double& s, double& a, double& c, double)
{
    if (midiPos >= midiIn.size()) return 0;
    const auto& e = midiIn[midiPos++]; o = e.offset; s = e.status; a = e.d1; c = e.d2; return s;
}
double NfBase::f_file_var(double h, double& v)
{
    const int f = (int) h;
    if (f > 0 && f < 4) { auto& o = files[f]; if (! o.open || o.sound || o.at >= o.numbers.size()) { v = 0; return 0; } v = o.numbers[o.at++]; return 1; }
    if (!stateReading) state->push_back(small(v));
    else v = statePos < state->size() ? (double) (*state)[statePos++] : 0.0;
    return 1;
}
double NfBase::f_file_mem(double h, double o, double n)
{
    const long a = (long) (o + 0.0001), k = (long) (n + 0.0001); const int f = (int) h;
    if (f > 0 && f < 4)
    {
        auto& q = files[f]; long i = 0;
        for (; i < k && q.open && q.sound && q.at < q.samples.size(); ++i) mm((double) (a + i)) = (double) q.samples[q.at++];
        return (double) i;
    }
    if (k <= 0) return 0;
    if (a < 0 || a >= memN) { ++outOfRange; return 0; }
    const long m = k > memN - a ? memN - a : k; if (m < k) ++outOfRange;
    double* p = M + a;
    if (!stateReading) { const size_t was = state->size(); state->resize(was + (size_t) m); float* q = state->data() + was; for (long i = 0; i < m; ++i) q[i] = small(p[i]); return (double) m; }
    const long there = (long) (state->size() - statePos), r = there < m ? there : m; const float* q = state->data() + statePos;
    for (long i = 0; i < r; ++i) p[i] = (double) q[i];
    for (long i = r; i < m; ++i) p[i] = 0;                         // a song that was cut short: silence, not what was there before
    statePos += (size_t) r; return (double) r;
}
double NfBase::f_file_avail(double h)
{
    const int f = (int) h;
    if (f > 0 && f < 4) return (double) (files[f].sound ? files[f].samples.size() - files[f].at : files[f].numbers.size() - files[f].at);
    return stateReading ? (double) (state->size() - statePos) : -1.0;
}
double NfBase::f_file_open(double name)
{
    if (host == nullptr) return -1;
    for (int f = 1; f < 4; ++f)
        if (! files[f].open)
        {
            auto& o = files[f]; o = File(); const auto n = text(name); const bool numbers = n.size() > 4 && n.compare(n.size() - 4, 4, ".txt") == 0;
            void* k = here(); o.sound = ! numbers; o.open = true;      // taken at once: the engine is let go of while the file is read, and the window or the start may open another one then
            if (! (numbers ? host->openText(n, o.numbers) : host->openSound(n, o.samples, o.channels, o.rate))) o = File();
            back(k);
            return o.open ? (double) f : -1.0;
        }
    return -1;
}
double NfBase::f_file_close(double h) { const int f = (int) h; if (f > 0 && f < 4) files[f] = File(); return 0; }
double NfBase::f_file_riff(double h, double& channels, double& rate) { const int f = (int) h; channels = rate = 0; if (f > 0 && f < 4 && files[f].sound) { channels = files[f].channels; rate = files[f].rate; } return 0; }

// ---- texts: 1 to 31 have a name in the code, from 1000 on they stand in it as they are
std::string NfBase::text(double i) const
{
    const long k = (long) (i + 0.0001);
    if (k >= 1000 && k < 1000 + literalCount) return literals[k - 1000];
    return k > 0 && k < (long) named.size() ? named[(size_t) k] : std::string();
}
double NfBase::f_strcpy(double to, double from) { const long k = (long) to; if (k > 0 && k < (long) named.size()) named[(size_t) k] = text(from); return to; }
double NfBase::f_strcat(double to, double from) { const long k = (long) to; if (k > 0 && k < (long) named.size() && named[(size_t) k].size() < 60000) named[(size_t) k] += text(from); return to; }
double NfBase::f_str_getchar(double s, double at) { const auto t = text(s); const long i = (long) at; return i >= 0 && i < (long) t.size() ? (double) (unsigned char) t[(size_t) i] : 0.0; }
double NfBase::f_str_setchar(double s, double at, double c)
{
    const long k = (long) s, i = (long) at; if (k < 1 || k >= (long) named.size()) return s;
    auto& t = named[(size_t) k]; if (i >= 0 && i < (long) t.size()) t[(size_t) i] = (char) (int) c; else if (i == (long) t.size() && i < 60000) t += (char) (int) c;
    return s;
}
double NfBase::f_sprintf(double to, double form, const double* v, int n)
{
    const auto f = text(form); std::string o; int k = 0; char b[128];
    for (size_t i = 0; i < f.size(); ++i)
    {
        if (f[i] != '%') { o += f[i]; continue; }
        if (i + 1 < f.size() && f[i + 1] == '%') { o += '%'; ++i; continue; }
        size_t e = i + 1; while (e < f.size() && ! std::isalpha((unsigned char) f[e])) ++e;
        if (e >= f.size() || e - i > 12) break;
        const std::string how = f.substr(i, e - i); const char c = f[e]; const double x = k < n ? v[k] : 0.0; ++k; i = e;
        if (c == 's') { o += text(x); continue; }
        if (c == 'd' || c == 'i') std::snprintf(b, sizeof b, (how + "lld").c_str(), (long long) x);
        else if (c == 'f' || c == 'g') std::snprintf(b, sizeof b, (how + c).c_str(), std::fabs(x) < 1e15 ? x : 0.0);
        else b[0] = 0;
        o += b;
    }
    const long t = (long) to; if (t > 0 && t < (long) named.size()) named[(size_t) t] = o;
    return to;
}

// ---- drawing: only written down here, painted later without holding up the sound
NfDraw& NfBase::draw(char what)
{
    static NfDraw spare; if (list.size() > 200000) return spare;
    list.emplace_back(); auto& d = list.back();
    d.what = what; d.add = ((int) *pen.mode & 1) != 0; d.on = (int) *pen.dest; d.r = (float) *pen.r; d.g = (float) *pen.g; d.b = (float) *pen.b; d.a = (float) *pen.a;
    return d;
}
static void put(NfDraw& d, std::initializer_list<double> v) { int i = 0; for (double x : v) d.v[i++] = std::isfinite(x) ? (float) x : 0.0f; }
double NfBase::f_gfx_rect(double x, double y, double w, double h, double) { put(draw('r'), { x, y, w, h }); return 0; }
double NfBase::f_gfx_line(double x, double y, double x2, double y2, double) { put(draw('l'), { x, y, x2, y2 }); return 0; }
double NfBase::f_gfx_circle(double x, double y, double r, double full, double) { put(draw(tr(full) ? 'c' : 'o'), { x, y, r }); return 0; }
double NfBase::f_gfx_triangle(double x, double y, double x2, double y2, double x3, double y3) { put(draw('t'), { x, y, x2, y2, x3, y3 }); return 0; }
double NfBase::f_gfx_arc(double x, double y, double r, double from, double to, double) { put(draw('a'), { x, y, r, from, to }); return 0; }
double NfBase::f_gfx_blit(double im, double, double, double sx, double sy, double sw, double sh, double x, double y, double w, double h) { auto& d = draw('b'); d.im = (int) im; put(d, { sx, sy, sw, sh, x, y, w, h }); return 0; }
double NfBase::f_gfx_drawstr(double s)
{
    auto& d = draw('s'); d.text = text(s); d.size = pen.size; put(d, { *pen.x, *pen.y });
    double w = 0, h = 0; if (host) host->measure(d.text, pen.size, w, h); *pen.x += w; return 0;
}
double NfBase::f_gfx_measurestr(double s, double& w, double& h) { double a = 0, c = 0; if (host) host->measure(text(s), pen.size, a, c); w = a; h = c; return 0; }
double NfBase::f_gfx_showmenu(double s) { if (host == nullptr) return 0; void* k = here(); const int r = host->choose(text(s), *pen.x, *pen.y); back(k); return r; }
double NfBase::f_gfx_getdropfile(double i, double to) { if (i < 0) { dropped.clear(); return 0; } if ((size_t) i >= dropped.size()) return 0; const long k = (long) to; if (k > 0 && k < (long) named.size()) named[(size_t) k] = dropped[(size_t) i]; return 1; }
double NfBase::f_gfx_getimgdim(double im, double& w, double& h) { auto p = pictures.find((int) im); w = p == pictures.end() ? 0 : p->second.first; h = p == pictures.end() ? 0 : p->second.second; return 0; }
double NfBase::f_gfx_setimgdim(double im, double w, double h) { pictures[(int) im] = { (int) w, (int) h }; auto& d = draw('n'); d.im = (int) im; put(d, { w, h }); return 0; }

double NfBase::power(double a, double b) { return std::pow(a, b); }
