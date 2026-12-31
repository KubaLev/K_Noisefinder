// NoiseFinder engine, the ground it stands on: memory, random numbers, fft and the calls the host answers.
// The rules here are those of REAPER's own script language (EEL2), so that translated code gives the same numbers.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <map>
#include <string>
#include <vector>
extern "C" {
#define WDL_FFT_REALSIZE 8
#include "fft.h"
}

struct NfMidi { double offset; int status, d1, d2; };

// one thing to draw: r box, l line, c disc, o circle, t triangle, a arc, b picture, s text, n new empty picture
struct NfDraw { char what = 0; bool add = false; int on = -1, im = 0, size = 0; float r = 0, g = 0, b = 0, a = 1, v[8] = {}; std::string text;
    bool operator== (const NfDraw& o) const { return what == o.what && add == o.add && on == o.on && im == o.im && size == o.size && r == o.r && g == o.g && b == o.b && a == o.a && std::equal(v, v + 8, o.v) && text == o.text; } };

// what the window and the files of a real host do. Everything here is called while the engine is locked
struct NfHost
{
    virtual ~NfHost() = default;
    virtual void measure(const std::string&, int size, double& w, double& h) { w = h = 0; }
    virtual int choose(const std::string&, double, double) { return 0; }                       // may wait: lets go of the lock meanwhile
    virtual bool openText(const std::string&, std::vector<double>&) { return false; }        // a file with one number a line
    virtual bool openSound(const std::string&, std::vector<float>&, int&, double&) { return false; }
};

struct NfBase
{
    static constexpr long BLOCK = 65536;
    const long memN, gmemN;
    double *M, *G;                                   // the instrument's memory, and what the REAPER version shares between copies
    double dummy = 0;
    double* SL[65] = {};                             // slider number to its value
    long outOfRange = 0;

    // set by the host
    double hostTime = 0;
    std::vector<NfMidi> midiIn; size_t midiPos = 0;
    uint64_t slidersTouched = 0;                     // bit n-1: the engine itself changed slider n
    std::vector<float>* state = nullptr; size_t statePos = 0; bool stateReading = false;

    // texts, the window's pen and files (used by the window's part only)
    NfHost* host = nullptr;
    std::vector<std::string> named = std::vector<std::string>(32); const char* const* literals = nullptr; int literalCount = 0;
    struct { double *x, *y, *a, *mode, *dest, *r, *g, *b; int size; } pen {};
    std::vector<NfDraw> list; std::vector<std::string> dropped; std::map<int, std::pair<int, int>> pictures;
    struct File { bool open = false, sound = false; std::vector<double> numbers; std::vector<float> samples; int channels = 0; double rate = 0; size_t at = 0; } files[4];

    std::vector<double> ordering;                                   // room for putting an fft in order, made beforehand: the audio thread asks for no memory
    NfBase(long mem, long gmem);
    virtual ~NfBase();
    NfBase(const NfBase&) = delete;
    NfBase& operator=(const NfBase&) = delete;

    void seed(uint32_t s);

public:
    uint32_t mt[624]; int mti = 624;
    uint32_t rnd32();
    static double power(double a, double b);     // kept out of sight: a compiler that sees pow(2, x) makes it exp2(x), which rounds differently

    static inline bool tr(double a) { return std::fabs(a) >= 0.00001; }
    // REAPER puts a 0 in place of an infinite, undefined or vanishingly small number when it's stored with =
    static inline double kept(double a) { uint64_t u; std::memcpy(&u, &a, 8); return ((u + 0x0010000000000000ULL) & 0x7ff0000000000000ULL) <= 0x0020000000000000ULL ? 0.0 : a; }
    static inline double b(bool x) { return x ? 1.0 : 0.0; }
    static inline double same(double a, double c) { return std::fabs(a - c) < 0.00001 ? 1.0 : 0.0; }
    static inline double diff(double a, double c) { return std::fabs(a - c) >= 0.00001 ? 1.0 : 0.0; }
    static inline double lt(double a, double c) { return a < c ? 1.0 : 0.0; }
    static inline double le(double a, double c) { return a <= c ? 1.0 : 0.0; }
    static inline double gt(double a, double c) { return a > c ? 1.0 : 0.0; }
    static inline double ge(double a, double c) { return a >= c ? 1.0 : 0.0; }
    static inline double mn(double a, double c) { return c < a ? c : a; }
    static inline double mx(double a, double c) { return c > a ? c : a; }
    static inline int64_t i64(double a) { return a > 9.2e18 ? INT64_MAX : a > -9.2e18 ? (int64_t) a : a == a ? INT64_MIN : 0; }
    static inline long cnt(double a) { return a >= 1048576.0 ? 1048576L : a >= 1.0 ? (long) a : 0L; }
    static inline double andi(double a, double c) { return (double) (i64(a) & i64(c)); }
    static inline double ori(double a, double c) { return (double) (i64(a) | i64(c)); }
    static inline double md(double a, double c) { int64_t y = i64(std::fabs(c)); return y ? (double) (i64(std::fabs(a)) % y) : 0.0; }
    static inline double sq(double a) { return a * a; }
    static inline double sgn(double a) { return a < 0 ? -1.0 : a > 0 ? 1.0 : a; }
    static inline double root(double a) { return std::sqrt(std::fabs(a)); }

    inline double& mm(double a) { double x = a + 0.00001; if (x > -1.0 && x < (double) memN) return M[(long) x]; ++outOfRange; dummy = 0; return dummy; }
    inline double& gm(double a) { double x = a + 0.00001; if (x > -1.0 && x < (double) gmemN) return G[(long) x]; ++outOfRange; dummy = 0; return dummy; }
    inline double& sl(double a) { int i = (int) (a + 0.00001); if (i > 0 && i < 65 && SL[i]) return *SL[i]; dummy = 0; return dummy; }

    double f_rand(double m);
    double f_memset(double d, double v, double n);
    double f_memcpy(double d, double s, double n);
    double f_fft(double a, double n);
    double f_ifft(double a, double n);
    double f_fft_permute(double a, double n);
    double f_fft_ipermute(double a, double n);
    double f_convolve_c(double a, double c, double n);
    double f_time_precise() { return hostTime; }
    double f_sliderchange(double m);
    double f_slider_automate(double m) { return f_sliderchange(m); }
    double f_midirecv(double& o, double& s, double& a, double& c, double maxOffset);
    double f_midisend(double, double, double, double) { return 0; }
    double f_file_var(double h, double& v);
    double f_file_mem(double h, double o, double n);
    double f_file_avail(double h);
    double f_file_open(double name);
    double f_file_close(double h);
    double f_file_riff(double h, double& channels, double& rate);

    std::string text(double i) const;
    double f_strcpy(double to, double from);
    double f_strcat(double to, double from);
    double f_strlen(double s) { return (double) text(s).size(); }
    double f_str_getchar(double s, double at);
    double f_str_setchar(double s, double at, double c);
    double f_sprintf(double to, double form, const double* v, int n);

    NfDraw& draw(char what);
    double f_gfx_set(double r, double g, double b, double a) { *pen.r = r; *pen.g = g; *pen.b = b; *pen.a = a; return 0; }
    double f_gfx_rect(double x, double y, double w, double h, double full);
    double f_gfx_line(double x, double y, double x2, double y2, double soft);
    double f_gfx_circle(double x, double y, double r, double full, double soft);
    double f_gfx_triangle(double x, double y, double x2, double y2, double x3, double y3);
    double f_gfx_arc(double x, double y, double r, double from, double to, double soft);
    double f_gfx_blit(double im, double scale, double turn, double sx, double sy, double sw, double sh, double x, double y, double w, double h);
    double f_gfx_setfont(double, double, double size) { pen.size = (int) size; return 0; }
    double f_gfx_drawstr(double s);
    double f_gfx_measurestr(double s, double& w, double& h);
    double f_gfx_showmenu(double s);
    double f_gfx_getdropfile(double i, double to);
    double f_gfx_getimgdim(double im, double& w, double& h);
    double f_gfx_setimgdim(double im, double w, double h);
    virtual void* here() { return nullptr; }                  // which section's own numbers are in use
    virtual void back(void*) {}
public:
    double fftx(int dir, double a, double n);
};
