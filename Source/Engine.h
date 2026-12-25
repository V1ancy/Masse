// Masse - detail-preserving clipper (Dietcoke audio)
//
// Signal flow, per channel:
//   drive
//   -> Or: instantaneous gain that lifts what is quiet (up to 6 dB) and vanishes at the ceiling. Lows and mids follow
//      it sample by sample, the highs follow its 30 ms average, so the bass does not modulate them
//   -> doors: side branches, after the Gyraf G21. The sound itself goes straight through; what exceeds the ceiling is
//      low-passed at 500 Hz (linear phase, so it stays aligned) and taken away, four times in a row. Kick and bass give
//      way and leave room for the mids and highs under the ceiling
//   -> clip of what still exceeds, 4x oversampled (2x from 88.2 kHz) with antiderivative anti-aliasing, in correction form
//   -> catch: what the oversampling filter pushes back over the ceiling is taken in by a short look-ahead gain, common to both
//      channels (a cut here, sample by sample, would alias). At or under the ceiling it does nothing
//   -> ceiling
// With Drive and Or at 0, a sound under 0 dBFS comes out as the delayed input times the ceiling, nothing else.
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <vector>

namespace ms
{
constexpr double pi = 3.14159265358979323846;
inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
inline double gainToDb (double g) { return 20.0 * std::log10 (std::max (g, 1e-12)); }

inline double bessel0 (double x) { double s = 1, t = 1; for (int k = 1; k < 31; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; }

// linear-phase low-pass, Kaiser window, sum = gain. fc in cycles per sample
inline std::vector<double> design (int n, double fc, double beta, double gain)
{
    std::vector<double> h ((size_t) n);
    const double c = (n - 1) / 2.0;
    double s = 0;
    for (int i = 0; i < n; ++i)
    {
        const double m = i - c, r = m / c;
        const double v = (std::abs (m) < 1e-6 ? 2 * fc : std::sin (2 * pi * fc * m) / (pi * m)) * bessel0 (beta * std::sqrt (std::max (0.0, 1 - r * r))) / bessel0 (beta);
        h[(size_t) i] = v; s += v;
    }
    for (auto& v : h) v *= gain / s;
    return h;
}

// eight independent sums, so that every compiler can vectorise it without relaxed maths
inline double dot (const double* a, const double* b, int n)
{
    double s[8] {};
    int i = 0;
    for (; i + 8 <= n; i += 8)
        for (int k = 0; k < 8; ++k) s[k] += a[i + k] * b[i + k];
    double t = 0;
    for (; i < n; ++i) t += a[i] * b[i];
    return t + ((s[0] + s[1]) + (s[2] + s[3])) + ((s[4] + s[5]) + (s[6] + s[7]));
}

// history written twice, so any window is contiguous. The filters are symmetric: oldest-first order is fine.
struct History
{
    static constexpr int size = 1024;
    double b[2 * size] {};
    int pos = 0;
    void reset() { std::fill (std::begin (b), std::end (b), 0.0); pos = 0; }
    inline void push (double x) { pos = (pos + 1) & (size - 1); b[pos] = b[pos + size] = x; }
    inline double at (int delay) const { return b[pos + size - delay]; }
    inline const double* window (int n) const { return b + pos + size - n + 1; }   // the last n samples, oldest first
};

// Curve with the ceiling at 1: straight up to the knee, then tanh. Works on the excess f(u) - u and its antiderivative.
struct Curve
{
    double knee = 0.75, span = 0.25, target = 0.9, wake = 0.525;
    // The knee never goes lower than what the drive can push over the ceiling: at 0 dB of drive, a sound that stays under
    // 0 dBFS is not touched at all; the whole Shape is reached once 1 / drive is below it (2.5 dB at 75 %).
    void set (double shape, double drive)
    {
        knee = std::max (std::min (shape, 0.995), std::min (1.0 / std::max (drive, 1e-6), 0.9999));
        span = 1 - knee; target = knee + 0.6 * span;
        wake = knee > 0.9 ? 0.63 + (knee - 0.9) * 3.7 : 0.7 * knee;      // level from which the oversampled clip starts running
        if (knee > 0.9998) { target = 1.0; wake = 1.0; }
    }
    static double lnCosh (double x) { return x + std::log1p (std::exp (-2 * x)) - 0.69314718055994531; }
    double excess (double u) const
    {
        const double m = std::abs (u);
        if (m <= knee) return 0.0;
        const double e = knee + span * std::tanh ((m - knee) / span) - m;
        return u < 0 ? -e : e;
    }
    double integral (double u) const
    {
        const double m = std::abs (u);
        if (m <= knee) return 0.0;
        return knee * (m - knee) + span * span * lnCosh ((m - knee) / span) - 0.5 * (m * m - knee * knee);
    }
};

// Gain that never lets a peak over 1: sliding minimum over the look-ahead, slow release, then a moving average of the same
// length. The average only ever sees gains that are low enough for the sample leaving the delay, so the ceiling is certain.
class Catch
{
public:
    void prepare (double sr)
    {
        len = std::max (8, (int) std::lround (sr * 0.0015));
        release = 1 - std::exp (-1.0 / (0.030 * sr));
        for (auto& d : dl) d.assign ((size_t) len, 0.0);
        q.assign ((size_t) len + 1, {}); head = tail = 0;
        box.assign ((size_t) len, 0.0);                      // 1 - gain, so that silence is exactly zero
        sum = held = 0; pos = 0; n = 0; idle = len * 2;
    }
    int latency() const { return len - 1; }

    inline void delay (double& l, double& r)
    {
        dl[0][(size_t) pos] = l; dl[1][(size_t) pos] = r;
        sum -= box[(size_t) pos]; box[(size_t) pos] = 0;
        pos = pos + 1 >= len ? 0 : pos + 1;
        l = dl[0][(size_t) pos]; r = dl[1][(size_t) pos];
        held = 0; head = tail; ++n; idle = std::min (idle + 1, 2 * len);
        if (idle >= len) sum = 0;
    }

    // left and right in, delayed and held under 1 out
    inline void process (double& l, double& r)
    {
        const double pk = std::max (std::abs (l), std::abs (r)), need = pk > 1.0 ? 1.0 - 1.0 / pk : 0.0;
        const int size = (int) q.size();
        while (head != tail && q[(size_t) ((tail + size - 1) % size)].v <= need) tail = (tail + size - 1) % size;
        q[(size_t) tail] = { need, n }; tail = (tail + 1) % size;
        if (n - q[(size_t) head].at >= len) head = (head + 1) % size;
        ++n;
        const double top = q[(size_t) head].v;
        held = top > held ? top : held + release * (top - held);
        if (held < 1e-7) held = 0;
        idle = held > 0 ? 0 : std::min (idle + 1, 2 * len);
        sum += held - box[(size_t) pos];
        box[(size_t) pos] = held;
        if (idle >= len) sum = 0;                            // no rounding left behind
        dl[0][(size_t) pos] = l; dl[1][(size_t) pos] = r;
        pos = pos + 1 >= len ? 0 : pos + 1;
        l = dl[0][(size_t) pos]; r = dl[1][(size_t) pos];
        if (idle < len)
        {
            const double g = 1.0 - sum / len;
            l = std::clamp (l * g, -1.0, 1.0); r = std::clamp (r * g, -1.0, 1.0);   // rounding only
        }
    }

private:
    struct Item { double v = 0; long long at = 0; };
    std::vector<Item> q; std::vector<double> dl[2], box;
    int len = 66, head = 0, tail = 0, pos = 0, idle = 0;
    long long n = 0;
    double release = 0.001, sum = 0, held = 0;
};

class Engine
{
public:
    static constexpr int numDoors = 4, osDelay = 32;

    struct Params
    {
        double driveDb = 3.0, shape = 75.0, detail = 35.0, goldDb = 0.0, ceilingDb = -0.3;
        bool strict = true;      // hard stop at the ceiling for the rare overshoots of the oversampling filter
        bool link = false;       // output lowered by exactly the Drive (fixed gain, safe to export)
        bool match = false;      // listening only: output brought to the loudness of the input
        bool delta = false, bypass = false;
    };

    // for the editor: Or (gain), and the whole clipping, doors included (peak reduction), in dB
    static constexpr int numStages = 2;
    std::atomic<float> nowDb[numStages] {}, maxDb[numStages] {};
    std::atomic<bool> resetMax { false };
    std::atomic<float> meterInDb { -100 }, meterOutDb { -100 }, outNowDb { -100 }, outMaxDb { -100 };   // output peak: now, held maximum

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        taps = std::min (1001, (int) std::floor (sr * 0.005 / 2) * 2 + 1);       // doors: 5 ms
        doorDelay = (taps - 1) / 2;
        hDoor = design (taps, 500.0 / sr, 4.0, 1.0);
        goldTaps = std::min (511, (int) std::floor (sr * 0.002 / 2) * 2 + 1);    // Or: 2 ms
        goldDelay = (goldTaps - 1) / 2;
        hGold = design (goldTaps, 2500.0 / sr, 5.0, 1.0);
        // up: odd length, down: even length. Delays up + down + half a sample for the ADAA = exactly 32 samples
        os = sr < 80000 ? 4 : 2;
        hold.prepare (sr);
        const auto hUp = design (32 * os - 1, 0.44 / os, 7.5, os);
        hDown = design (32 * os + 2, 0.44 / os, 7.5, 1.0);
        for (int j = 0; j < os; ++j)
        {
            // polyphase branch j, stored for an oldest-first window
            phase[j].assign (32, 0.0);
            for (int i = 0; i < 32; ++i) { const int k = j + os * i; if (k < (int) hUp.size()) phase[j][(size_t) (31 - i)] = hUp[(size_t) k]; }
        }
        for (auto& c : ch)
        {
            for (auto& h : c.y) h.reset();
            for (auto& h : c.over) h.reset();
            c.dry.assign ((size_t) latency() + 1, 0.0); c.dryPos = 0;
            c.goldIn.reset(); c.goldGain.reset(); c.up.reset(); c.down.reset();
            std::fill (std::begin (c.quiet), std::end (c.quiet), 1 << 20);
            c.clipQuiet = 1 << 20; c.goldMean = c.lastU = c.lastInt = 0;
        }
        rmsIn = rmsOut = 0; matchGain = 1; meterIn = meterOut = 0;
        winN = 0; std::fill (std::begin (win), std::end (win), 0.0);
        std::fill (std::begin (mx), std::end (mx), 0.0); outMax = 0;
        fresh = true;
    }

    int latency() const { return numDoors * doorDelay + goldDelay + osDelay + hold.latency(); }

    void setParams (const Params& p)
    {
        cur = p;
        if (fresh)
        {
            fresh = false;
            drive = dbToGain (p.driveDb); ceiling = dbToGain (p.ceilingDb); gold = dbToGain (p.goldDb) - 1; detail = p.detail / 100;
            shape = p.shape / 100; curve.set (shape, drive); linkMix = p.link ? 1 : 0; bypassMix = p.bypass ? 1 : 0; deltaMix = p.delta ? 1 : 0;
        }
    }

    void process (float* left, float* right, int n)
    {
        float* io[2] = { left, right };
        const double tDrive = dbToGain (cur.driveDb), tCeil = dbToGain (cur.ceilingDb), tGold = dbToGain (cur.goldDb) - 1, tDet = cur.detail / 100, tShape = cur.shape / 100;
        const double cs = coef (0.02), cMix = coef (0.008), cMean = coef (0.03), cRms = coef (1.0), cMatch = coef (0.4);
        const double fall = std::pow (10.0, -1.0 / sr);   // -20 dB/s
        const int winLen = std::max (1, (int) (sr * 0.05));

        for (int i = 0; i < n; ++i)
        {
            glide (drive, tDrive, cs); glide (ceiling, tCeil, cs); glide (gold, tGold, cs); glide (detail, tDet, cs);
            const bool moving = shape != tShape || curveDrive != drive;
            glide (shape, tShape, cs);
            if (moving) { curveDrive = drive; curve.set (shape, drive); }
            glide (linkMix, cur.link ? 1.0 : 0.0, cs);
            const double outGain = ceiling * (1 + linkMix * (1 / drive - 1));
            glide (bypassMix, cur.bypass ? 1.0 : 0.0, cMix); glide (deltaMix, cur.delta ? 1.0 : 0.0, cMix);
            const double tMatch = cur.match && rmsOut > 1e-9 && rmsIn > 1e-9 ? std::clamp (std::sqrt (rmsIn / rmsOut), 0.02, 4.0) : 1.0;
            glide (matchGain, tMatch, cMatch);
            double pIn = 0, pOut = 0, zs[2], drys[2];

            for (int c = 0; c < 2; ++c)
            {
                auto& s = ch[c];
                double x = io[c][i];
                if (! std::isfinite (x)) x = 0;
                s.dry[(size_t) s.dryPos] = x;
                s.dryPos = s.dryPos + 1 >= (int) s.dry.size() ? 0 : s.dryPos + 1;
                const double dry = s.dry[(size_t) s.dryPos];

                // ---- Or
                double y = x * drive;
                const double room = 1 - std::min (1.0, std::abs (y)), g = gold * room * room;
                s.goldIn.push (y);
                s.goldGain.push (y * g);
                s.goldMean += cMean * (g - s.goldMean);
                y = s.goldIn.at (goldDelay);
                win[0] += y * y;
                if (gold > 0)
                {
                    const double low = dot (hGold.data(), s.goldIn.window (goldTaps), goldTaps);
                    y += dot (hGold.data(), s.goldGain.window (goldTaps), goldTaps) + (y - low) * s.goldMean;
                }
                win[1] += y * y;
                win[2] = std::max (win[2], std::abs (y));

                // ---- doors: linear phase, only the excess goes through the branch. The first pass takes exactly the
                // excess, the next ones a little more: stronger from the start, it would dent a loud bass
                const double t = curve.target;
                for (int k = 0; k < numDoors; ++k)
                {
                    const double r = y > t ? y - t : y < -t ? y + t : 0.0;
                    s.y[k].push (y);
                    s.over[k].push (r);
                    s.quiet[k] = r != 0 ? 0 : std::min (s.quiet[k] + 1, 1 << 20);
                    y = s.y[k].at (doorDelay);
                    if (s.quiet[k] <= taps && detail > 0) y -= (1.0 + 0.2 * k) * detail * dot (hDoor.data(), s.over[k].window (taps), taps);
                }

                // ---- oversampled clip, as a correction
                s.up.push (y);
                s.clipQuiet = std::abs (y) > curve.wake ? 0 : std::min (s.clipQuiet + 1, 1 << 20);
                double corr = 0;
                if (s.clipQuiet < 80)
                {
                    for (int j = 0; j < os; ++j)
                    {
                        const double u = dot (phase[j].data(), s.up.window (32), 32), I = curve.integral (u), d = u - s.lastU;
                        const double e = std::abs (d) < 1e-5 ? curve.excess (0.5 * (u + s.lastU)) : (I - s.lastInt) / d;
                        s.lastU = u; s.lastInt = I;
                        s.down.push (e);
                        if (j == 0) corr = dot (hDown.data(), s.down.window ((int) hDown.size()), (int) hDown.size());
                    }
                }
                else
                {
                    for (int j = 0; j < os; ++j) s.down.push (0.0);
                    s.lastU = y; s.lastInt = 0;
                }
                zs[c] = s.up.at (osDelay) + corr;
                drys[c] = dry;
            }
            if (cur.strict) hold.process (zs[0], zs[1]);
            else hold.delay (zs[0], zs[1]);
            for (int c = 0; c < 2; ++c)
            {
                const double z = zs[c], dry = drys[c];
                win[4] = std::max (win[4], std::abs (z));

                const double out = z * outGain;
                rmsIn += 0.5 * cRms * (dry * dry - rmsIn); rmsOut += 0.5 * cRms * (out * out - rmsOut);
                const double wet = out * matchGain, del = (dry * drive - z) * outGain;
                double v = wet + deltaMix * (del - wet);
                v += bypassMix * (dry - v);
                io[c][i] = (float) v;
                pIn = std::max (pIn, std::abs (dry)); pOut = std::max (pOut, std::abs (v));
                win[8] = std::max (win[8], std::abs (v));
            }
            meterIn = std::max (pIn, meterIn * fall); meterOut = std::max (pOut, meterOut * fall);
            if (++winN >= winLen) publish();
        }
        meterInDb = (float) gainToDb (meterIn); meterOutDb = (float) gainToDb (meterOut);
    }

private:
    double coef (double seconds) const { return 1 - std::exp (-1.0 / (seconds * sr)); }
    // one-pole that lands exactly on its target
    static inline void glide (double& v, double target, double c)
    {
        if (v == target) return;
        v += c * (target - v);
        if (std::abs (v - target) < 1e-6) v = target;
    }

    // 50 ms windows (the two ends are a few ms apart, which does not matter for a display)
    void publish()
    {
        if (resetMax.exchange (false)) { for (auto& m : mx) m = 0; outMax = 0; }
        outMax = std::max (outMax, win[8]);
        outNowDb = win[8] > 1e-5 ? (float) gainToDb (win[8]) : -100.0f; outMaxDb = outMax > 1e-5 ? (float) gainToDb (outMax) : -100.0f;
        const bool live = win[2] > 1e-3;
        const double now[numStages] = { live && win[0] > 0 ? std::max (0.0, 0.5 * gainToDb (win[1] / win[0])) : 0.0,
                                        live ? std::max (0.0, gainToDb (win[2]) - gainToDb (win[4])) : 0.0 };
        for (int k = 0; k < numStages; ++k)
        {
            mx[k] = std::max (mx[k], now[k]);
            nowDb[k] = (float) now[k]; maxDb[k] = (float) mx[k];
        }
        std::fill (std::begin (win), std::end (win), 0.0);
        winN = 0;
    }

    struct Channel
    {
        std::vector<double> dry; int dryPos = 0;
        History goldIn, goldGain, y[numDoors], over[numDoors], up, down;
        int quiet[numDoors] {}, clipQuiet = 0;
        double goldMean = 0, lastU = 0, lastInt = 0;
    } ch[2];

    Params cur;
    Curve curve;
    Catch hold;
    double sr = 48000;
    int taps = 241, doorDelay = 120, goldTaps = 97, goldDelay = 48, os = 4;
    std::vector<double> hDoor, hGold, hDown, phase[4];
    bool fresh = true;
    double curveDrive = 0, drive = 1, ceiling = 1, gold = 0, detail = 0.7, shape = 0.75, linkMix = 0, bypassMix = 0, deltaMix = 0, matchGain = 1;
    double rmsIn = 0, rmsOut = 0, meterIn = 0, meterOut = 0;
    double win[9] {}, mx[numStages] {}, outMax = 0;
    int winN = 0;
};
} // namespace ms
