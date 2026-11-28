#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cmath>
#include <algorithm>

namespace dkc
{
    inline const char* noteName (int pc)
    {
        static const char* n[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
        return n[((pc % 12) + 12) % 12];
    }
    // key index: 0-11 major, 12-23 natural minor (tonic = idx % 12). Returns 12-bit pitch-class mask.
    inline uint16_t scaleMask (int key)
    {
        if (key < 0) return 0;
        static const int maj[7] = { 0,2,4,5,7,9,11 }, mn[7] = { 0,2,3,5,7,8,10 };
        const int* iv = key < 12 ? maj : mn; uint16_t m = 0;
        for (int i = 0; i < 7; ++i) m |= (uint16_t) (1 << ((key % 12 + iv[i]) % 12));
        return m;
    }
}

// Runs on a background thread (never on the audio thread).
class Analyzer
{
public:
    static constexpr int kOrder = 15, kN = 1 << kOrder;              // long FFT = fine pitch resolution
    static constexpr int fOrder = 10, fN = 1 << fOrder, fHop = 512;  // onset FFT
    static constexpr int maxFrames = 2048;                           // ~23 s of onset envelope

    std::atomic<float> bpm { 0.f }, confidence { 0.f }, tuningCents { 0.f };
    std::atomic<int>   key { -1 }, alt { -1 }, stable { 0 };
    std::atomic<bool>  locked { false };

    static int relative (int k) { return k < 12 ? 12 + (k + 9) % 12 : (k - 12 + 3) % 12; }

    Analyzer()
    {
        for (int i = 0; i < kN; ++i) hannK[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (kN - 1));
        for (int i = 0; i < fN; ++i) hannF[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (fN - 1));
    }

    void prepare (double sr) { sampleRate = sr; reset(); }

    void reset()
    {
        keyFifo.fill (0); oFifo.fill (0); prevLm.fill (0); ring.fill (0); chroma.fill (0);
        kPos = oPos = head = count = sinceBpm = challenger = stableCnt = 0;
        tunX = tunY = tuning = 0; shown = -1;
        bpm = 0.f; confidence = 0.f; tuningCents = 0.f; key = -1; alt = -1; stable = 0;
    }

    void process (const float* x, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float s = x[i];
            keyFifo[(size_t) kPos++] = s;
            if (kPos == kN) { keyFrame(); std::copy (keyFifo.begin() + kN / 2, keyFifo.end(), keyFifo.begin()); kPos = kN / 2; }
            oFifo[(size_t) oPos++] = s;
            if (oPos == fN) { onsetFrame(); std::copy (oFifo.begin() + fHop, oFifo.end(), oFifo.begin()); oPos = fN - fHop; }
        }
    }

private:
    double sampleRate = 44100.0;
    juce::dsp::FFT fftKey { kOrder }, fftOnset { fOrder };
    std::array<float, kN> keyFifo {}, hannK {};
    std::array<float, 2 * kN> fftK {};
    std::array<float, fN> oFifo {}, hannF {};
    std::array<float, 2 * fN> fftO {};
    std::array<float, fN / 2> prevLm {};
    std::array<float, maxFrames> ring {}, tmp {};
    std::array<double, 12> chroma {};
    int kPos = 0, oPos = 0, head = 0, count = 0, sinceBpm = 0, shown = -1, challenger = 0, stableCnt = 0;
    double tunX = 0, tunY = 0, tuning = 0;

    // ---------------- BPM: spectral-flux onset envelope + enhanced autocorrelation ----------------
    void onsetFrame()
    {
        for (int i = 0; i < fN; ++i) fftO[(size_t) i] = oFifo[(size_t) i] * hannF[(size_t) i];
        std::fill (fftO.begin() + fN, fftO.end(), 0.f);
        fftOnset.performFrequencyOnlyForwardTransform (fftO.data());
        const int hi = std::min (fN / 2 - 1, (int) (8000.0 * fN / sampleRate));
        float flux = 0;
        for (int k = 2; k < hi; ++k)
        {
            const float lm = std::log1p (fftO[(size_t) k] * 0.1f);
            flux += std::max (0.0f, lm - prevLm[(size_t) k]);
            prevLm[(size_t) k] = lm;
        }
        ring[(size_t) head] = flux;
        head = (head + 1) % maxFrames;
        count = std::min (count + 1, maxFrames);
        if (++sinceBpm >= 172) { sinceBpm = 0; estimateBpm(); }   // ~every 2 s
    }

    void estimateBpm()
    {
        const double fps = sampleRate / fHop;
        if (count < (int) (5 * fps)) return;
        double mean = 0;
        for (int i = 0; i < count; ++i)
        {
            tmp[(size_t) i] = ring[(size_t) ((head - count + i + maxFrames) % maxFrames)];
            mean += tmp[(size_t) i];
        }
        mean /= count;
        double energy = 0;
        for (int i = 0; i < count; ++i) { tmp[(size_t) i] -= (float) mean; energy += (double) tmp[(size_t) i] * tmp[(size_t) i]; }
        if (energy < 1e-6) return;

        auto acAt = [&] (double lag) -> double
        {
            const int l0 = (int) lag, m = count - l0 - 1;
            if (m < count / 2) return 0.0;
            const double fr = lag - l0; double s = 0;
            for (int i = 0; i < m; ++i)
                s += tmp[(size_t) i] * ((1 - fr) * tmp[(size_t) (i + l0)] + fr * tmp[(size_t) (i + l0 + 1)]);
            return s / energy * (double) count / m;
        };

        double best = 0, bestBpm = 0;
        for (double b = 70.0; b <= 180.0; b += 0.25)
        {
            const double lag = 60.0 * fps / b;
            const double sc = (acAt (lag) + 0.5 * acAt (2 * lag) + 0.25 * acAt (4 * lag))
                            * std::exp (-0.5 * std::pow (std::log2 (b / 120.0) / 0.9, 2.0));
            if (sc > best) { best = sc; bestBpm = b; }
        }
        if (bestBpm <= 0) return;
        const float old = bpm.load();
        bpm = (old > 0 && std::abs (bestBpm - old) < old * 0.02) ? (float) (0.7 * old + 0.3 * bestBpm) : (float) bestBpm;
    }

    // ---------------- KEY: peak-picked, tuning-corrected chroma + two key profiles ----------------
    void keyFrame()
    {
        float rms = 0;
        for (float s : keyFifo) rms += s * s;
        if (std::sqrt (rms / kN) < 1e-4f) return;

        for (int i = 0; i < kN; ++i) fftK[(size_t) i] = keyFifo[(size_t) i] * hannK[(size_t) i];
        std::fill (fftK.begin() + kN, fftK.end(), 0.f);
        fftKey.performFrequencyOnlyForwardTransform (fftK.data());

        const double binHz = sampleRate / kN, twoPi = juce::MathConstants<double>::twoPi;
        const int kLo = (int) (70.0 / binHz) + 2, kHi = std::min ((int) (3000.0 / binHz), kN / 2 - 2);
        float maxMag = 0;
        for (int k = kLo; k <= kHi; ++k) maxMag = std::max (maxMag, fftK[(size_t) k]);
        if (maxMag <= 0) return;
        const float thr = maxMag * 0.03f;

        std::array<double, 12> frame {}; double sumW = 0, tx = 0, ty = 0;
        for (int k = kLo; k <= kHi; ++k)
        {
            const float b = fftK[(size_t) k];
            if (b < thr || b < fftK[(size_t) k - 1] || b < fftK[(size_t) k + 1]) continue;   // spectral peaks only
            const double la = std::log (fftK[(size_t) k - 1] + 1e-9), lb = std::log ((double) b + 1e-9), lc = std::log (fftK[(size_t) k + 1] + 1e-9);
            const double den = la - 2 * lb + lc;
            const double d = den != 0 ? juce::jlimit (-0.5, 0.5, 0.5 * (la - lc) / den) : 0.0;   // parabolic interpolation
            const double f = (k + d) * binHz;
            const double midi = 69.0 + 12.0 * std::log2 (f / 440.0);
            double w = std::sqrt ((double) b / maxMag);
            if (f < 260.0) w *= 1.4;                                                          // bass carries the root
            tx += w * std::cos (twoPi * midi); ty += w * std::sin (twoPi * midi);
            const double adj = midi - tuning, nearest = std::round (adj);
            const double close = std::cos (twoPi * (adj - nearest));                          // ignore off-grid peaks
            if (close <= 0) continue;
            const int pc = (((int) nearest % 12) + 12) % 12;
            frame[(size_t) pc] += w * close; sumW += w * close;
        }
        if (sumW <= 0) return;

        tunX = tunX * 0.9 + tx; tunY = tunY * 0.9 + ty;                                       // song tuning vs A440
        tuning = std::atan2 (tunY, tunX) / twoPi;
        tuningCents = (float) (tuning * 100.0);

        for (size_t i = 0; i < 12; ++i) chroma[i] = chroma[i] * 0.992 + frame[i] / sumW;
        detectKey();
    }

    static double pearson (const std::array<double, 12>& c, const double* p, int t)
    {
        double cm = 0, pm = 0;
        for (int i = 0; i < 12; ++i) { cm += c[(size_t) i]; pm += p[i]; }
        cm /= 12; pm /= 12;
        double num = 0, dc = 0, dp = 0;
        for (int i = 0; i < 12; ++i)
        {
            const double a = c[(size_t) ((t + i) % 12)] - cm, b = p[i] - pm;
            num += a * b; dc += a * a; dp += b * b;
        }
        return num / (std::sqrt (dc * dp) + 1e-12);
    }

    void detectKey()
    {
        static const double ks[2][12] = { { 6.35,2.23,3.48,2.33,4.38,4.09,2.52,5.19,2.39,3.66,2.29,2.88 },
                                          { 6.33,2.68,3.52,5.38,2.60,3.53,2.54,4.75,3.98,2.69,3.34,3.17 } };
        static const double tp[2][12] = { { 5.0,2.0,3.5,2.0,4.5,4.0,2.0,4.5,2.0,3.5,1.5,4.0 },
                                          { 5.0,2.0,3.5,4.5,2.0,4.0,2.0,4.5,3.5,2.0,1.5,4.0 } };
        std::array<double, 24> sc {}; int bi = 0;
        for (int m = 0; m < 2; ++m)
            for (int t = 0; t < 12; ++t)
            {
                sc[(size_t) (m * 12 + t)] = 0.5 * pearson (chroma, ks[m], t) + 0.5 * pearson (chroma, tp[m], t);
                if (sc[(size_t) (m * 12 + t)] > sc[(size_t) bi]) bi = m * 12 + t;
            }

        // hysteresis: only switch when a challenger clearly wins several frames in a row
        if (shown < 0) { shown = bi; stableCnt = 0; }
        else if (bi != shown)
        {
            if (sc[(size_t) bi] > sc[(size_t) shown] + 0.03) { if (++challenger >= 3) { shown = bi; challenger = 0; stableCnt = 0; } }
            else challenger = 0;
        }
        else { challenger = 0; ++stableCnt; }

        if (locked.load()) return;

        int a = -1; double ab = -2; const int rel = relative (shown);
        for (int i = 0; i < 24; ++i)
            if (i != shown && i != rel && sc[(size_t) i] > ab) { ab = sc[(size_t) i]; a = i; }
        key = shown; alt = a; stable = stableCnt;
        confidence = (float) juce::jlimit (0.0, 1.0, sc[(size_t) shown]);
    }
};
