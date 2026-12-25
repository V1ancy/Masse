// Offline checks of the Masse engine (no JUCE): c++ -O2 -std=c++17 -ISource tests/engine_test.cpp
#include "Engine.h"
#include <cstdint>
#include <cstdio>
#include <memory>

static int failures = 0;
static void check (bool ok, const char* what, double v = 0)
{
    std::printf ("%s  %-62s %10.4f\n", ok ? "OK  " : "FAIL", what, v);
    if (! ok) ++failures;
}
using Sig = std::vector<float>;
struct Out { Sig l; int latency; };

static Out run (const Sig& in, ms::Engine::Params p, double sr = 48000, int block = 480)
{
    auto e = std::make_unique<ms::Engine>();
    e->prepare (sr); e->setParams (p);
    Sig l = in, r = in;
    for (size_t i = 0; i < in.size(); i += (size_t) block)
        e->process (l.data() + i, r.data() + i, (int) std::min ((size_t) block, in.size() - i));
    return { l, e->latency() };
}
static double peak (const Sig& v) { double p = 0; for (float x : v) p = std::max (p, (double) std::abs (x)); return p; }
static double rms (const Sig& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i]; return std::sqrt (s / (double) (b - a)); }

// loud 50 Hz bass + quiet 7 kHz tone standing in for the hats
static Sig bassAndTop (double sr, double sec, double bass, double top)
{
    Sig s ((size_t) (sr * sec));
    for (size_t i = 0; i < s.size(); ++i) s[i] = (float) (bass * std::sin (2 * ms::pi * 50 * (double) i / sr) + top * std::sin (2 * ms::pi * 7000 * (double) i / sr));
    return s;
}
static double amp (const Sig& v, double f, double sr, size_t from, size_t n)
{
    double c = 0, s = 0;
    for (size_t i = 0; i < n; ++i) { const double w = 2 * ms::pi * f * (double) i / sr; c += v[from + i] * std::cos (w); s += v[from + i] * std::sin (w); }
    return 2 * std::sqrt (c * c + s * s) / (double) n;
}

int main()
{
    const double sr = 48000;
    ms::Engine::Params p; p.driveDb = 0; p.ceilingDb = 0;

    { // nothing over the ceiling: bit-exact, latency as announced
        const auto in = bassAndTop (sr, 1.0, 0.4, 0.1);
        const auto o = run (in, p);
        double err = 0; for (size_t i = (size_t) o.latency; i < in.size(); ++i) err = std::max (err, (double) std::abs (o.l[i] - in[i - (size_t) o.latency]));
        check (err == 0.0, "quiet signal: bit-exact, latency correct", err);
    }
    { // Drive 0, default shape, a loud sound right up to 0 dBFS: nothing is clipped, and the display says so
        const auto in = bassAndTop (sr, 1.0, 0.95, 0.05);
        auto q = p; q.shape = 75; q.detail = 35;
        const auto o = run (in, q);
        double err = 0; for (size_t i = (size_t) o.latency; i < in.size(); ++i) err = std::max (err, (double) std::abs (o.l[i] - in[i - (size_t) o.latency]));
        check (err == 0.0, "Drive 0: full-scale sound untouched", err);
    }
    { // Detail keeps the top while the bass is clipped, at a small cost in level
        const auto in = bassAndTop (sr, 3.0, 0.95, 0.05);
        auto q = p; q.driveDb = 8; q.shape = 100;
        const double g = ms::dbToGain (8) * 0.05;
        q.detail = 0;   const auto a = run (in, q);
        q.detail = 100; const auto b = run (in, q);
        const double ka = amp (a.l, 7000, sr, 48000, 48000) / g, kb = amp (b.l, 7000, sr, 48000, 48000) / g;
        check (ka < 0.6, "Detail 0: the top is lost (share kept)", ka);
        check (kb > 0.8, "Detail 100: the top is kept (share kept)", kb);
        const double cost = ms::gainToDb (rms (a.l, 48000, 96000) / rms (b.l, 48000, 96000));
        check (cost < 3.5, "Detail 100: cost in level (dB)", cost);
    }
    { // ... and the mids too (a door set too high keeps the highs but eats them)
        Sig in = bassAndTop (sr, 3.0, 0.95, 0.0);
        for (size_t i = 0; i < in.size(); ++i) in[i] += (float) (0.05 * std::sin (2 * ms::pi * 930 * (double) i / sr));
        auto q = p; q.driveDb = 8; q.shape = 100; q.detail = 100;
        const double k = amp (run (in, q).l, 930, sr, 48000, 48000) / (ms::dbToGain (8) * 0.05);
        check (k > 0.8, "Detail 100: the mids are kept (share kept)", k);
    }
    { // ceiling, extreme settings, sample rates, odd blocks
        for (double r : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            Sig in ((size_t) r); uint32_t seed = 7;
            for (auto& x : in) { seed = seed * 1664525u + 1013904223u; x = (float) ((seed >> 8) / 8388608.0 - 1.0); }
            auto q = p; q.driveDb = 24; q.goldDb = 6; q.detail = 100; q.shape = 0; q.ceilingDb = -1;
            const auto o = run (in, q, r, 333);
            bool finite = true; for (float x : o.l) finite = finite && std::isfinite (x);
            check (finite && peak (o.l) <= ms::dbToGain (-1) + 1e-6, "noise +24 dB: finite and under the ceiling (dB)", ms::gainToDb (peak (o.l)));
        }
    }
    { // Or: lifts what is quiet, leaves what is at the ceiling
        auto q = p; q.goldDb = 6;
        const auto in = bassAndTop (sr, 2.0, 0.01, 0.0);
        const auto o = run (in, q);
        const double d = ms::gainToDb (rms (o.l, 48000, 96000) / rms (in, 48000, 96000));
        check (d > 5.5 && d < 6.1, "Or 6 dB: a quiet passage rises (dB)", d);
        const auto loud = bassAndTop (sr, 2.0, 0.99, 0.0);
        auto q0 = q; q0.goldDb = 0;
        const double pk = ms::gainToDb (peak (run (loud, q).l) / peak (run (loud, q0).l));
        check (std::abs (pk) < 0.2, "Or 6 dB: the peaks do not move (dB)", pk);
    }
    for (bool strict : { false, true })
    { // aliasing of a clipped 7 kHz tone, without then with the strict ceiling
        Sig in ((size_t) sr * 2); for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (0.95 * std::sin (2 * ms::pi * 7001 * (double) i / sr));
        auto q = p; q.driveDb = 6; q.shape = 95; q.detail = 0; q.strict = strict;
        const auto o = run (in, q);
        const double a1 = amp (o.l, 7001, sr, 48000, 48000);
        double al = 0; for (int k = 5; k < 60; k += 2) { double f = std::fmod (k * 7001.0, sr); if (f > sr / 2) f = sr - f; if (f < 20000) al += std::pow (amp (o.l, f, sr, 48000, 48000), 2); }
        const double dB = 10 * std::log10 (al / (a1 * a1) + 1e-20);
        check (dB < -65, strict ? "aliasing of a clipped 7 kHz tone, strict ceiling (dB)" : "aliasing of a clipped 7 kHz tone (dB)", dB);
    }
    { // bypass = delayed input; equal loudness brings the output back to the input level
        const auto in = bassAndTop (sr, 5.0, 0.6, 0.05);
        auto q = p; q.driveDb = 12; q.bypass = true;
        const auto o = run (in, q);
        double err = 0; for (size_t i = (size_t) o.latency; i < in.size(); ++i) err = std::max (err, (double) std::abs (o.l[i] - in[i - (size_t) o.latency]));
        check (err == 0.0, "bypass: bit-exact", err);
        q.bypass = false; q.match = true;
        const double d = ms::gainToDb (rms (run (in, q).l, 192000, 240000) / rms (in, 192000, 240000));
        check (std::abs (d) < 0.3, "equal loudness (dB)", d);
    }
    { // Drive link: a quiet signal keeps its level whatever the Drive
        const auto in = bassAndTop (sr, 1.0, 0.05, 0.01);
        auto q = p; q.driveDb = 12; q.link = true;
        const double d = ms::gainToDb (rms (run (in, q).l, 24000, 48000) / rms (in, 24000, 48000));
        check (std::abs (d) < 0.01, "Drive linked: level unchanged (dB)", d);
    }
    { // moving every knob at once does not click
        auto e = std::make_unique<ms::Engine>(); e->prepare (sr);
        auto q = p; q.driveDb = 3; e->setParams (q);
        Sig l = bassAndTop (sr, 1.0, 0.5, 0.0), r = l;
        e->process (l.data(), r.data(), 24000);
        q.driveDb = 9; q.goldDb = 3; q.detail = 20; q.shape = 100; e->setParams (q);
        e->process (l.data() + 24000, r.data() + 24000, 24000);
        double step = 0; for (size_t i = 12000; i < l.size(); ++i) step = std::max (step, (double) std::abs (l[i] - l[i - 1]));
        check (step < 0.03, "settings jump: no click (largest step)", step);
    }
    std::printf (failures ? "\n%d FAILURE(S)\n" : "\nall good\n", failures);
    return failures ? 1 : 0;
}
