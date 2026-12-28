#include "nf_base.h"
#include <mutex>
#include <chrono>

// the ordering of the fft's results, from WDL's eel_fft.h (Cockos, see its licence there): only the two tables' worth of code we need
static void reorder(int bits, WDL_FFT_COMPLEX* d, bool fwd)
{
    static thread_local std::vector<WDL_FFT_COMPLEX> tmp;
    const int n = 1 << bits; const int* t = WDL_fft_permute_tab(n);
    if (!t) return;
    if ((int) tmp.size() < n) tmp.resize((size_t) 32768);
    std::memcpy(tmp.data(), d, sizeof(WDL_FFT_COMPLEX) * (size_t) n);
    if (fwd) for (int i = 0; i < n; ++i) d[i] = tmp[(size_t) t[i]];
    else     for (int i = 0; i < n; ++i) d[t[i]] = tmp[(size_t) i];
}

NfBase::NfBase(long mem, long gmem) : memN(mem), gmemN(gmem)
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
    if (dir & 4) reorder(bits, p, dir == 4); else WDL_fft(p, (int) n, dir);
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
double NfBase::f_file_var(double, double& v)
{
    if (!stateReading) state->push_back(small(v));
    else v = statePos < state->size() ? (double) (*state)[statePos++] : 0.0;
    return 1;
}
double NfBase::f_file_mem(double, double o, double n)
{
    const long a = (long) (o + 0.0001), k = (long) (n + 0.0001);
    for (long i = 0; i < k; ++i)
    {
        if (a + i < 0 || a + i >= memN) { ++outOfRange; return (double) i; }
        if (!stateReading) state->push_back(small(M[a + i]));
        else if (statePos < state->size()) M[a + i] = (double) (*state)[statePos++];
        else return (double) i;
    }
    return (double) k;
}


double NfBase::power(double a, double b) { return std::pow(a, b); }
