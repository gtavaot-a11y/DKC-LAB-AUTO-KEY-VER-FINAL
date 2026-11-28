#include "Analyzer.h"
#include <algorithm>
#include <cmath>

namespace dkc
{
namespace
{
constexpr double pi = 3.14159265358979323846;

struct Tables
{
    explicit Tables (size_t n) : window (n), twiddle (n / 2)
    {
        for (size_t i = 0; i < n; ++i) window[i] = 0.5f - 0.5f * (float) std::cos (2.0 * pi * (double) i / (double) (n - 1));
        for (size_t i = 0; i < n / 2; ++i)
            twiddle[i] = { (float) std::cos (-2.0 * pi * (double) i / (double) n), (float) std::sin (-2.0 * pi * (double) i / (double) n) };
    }
    std::vector<float> window;
    std::vector<std::complex<float>> twiddle;
};

void fft (std::vector<std::complex<float>>& a, const Tables& tables)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const size_t stride = n / len;
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k];
                const auto w = tables.twiddle[k * stride], x = a[i + k + len / 2];
                const std::complex<float> v (x.real() * w.real() - x.imag() * w.imag(),
                                             x.real() * w.imag() + x.imag() * w.real());
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
    }
}

std::vector<float> magnitudes (const std::vector<float>& ring, int writePos, const Tables& tables)
{
    const int size = (int) tables.window.size();
    std::vector<std::complex<float>> buf ((size_t) size);
    const int n = (int) ring.size();
    for (int i = 0; i < size; ++i)
    {
        buf[(size_t) i] = ring[(size_t) ((writePos - size + i + n) % n)] * tables.window[(size_t) i];
    }
    fft (buf, tables);
    std::vector<float> mag ((size_t) size / 2);
    for (size_t i = 0; i < mag.size(); ++i) mag[i] = std::abs (buf[i]) * 4.0f / (float) size;
    return mag;
}

double correlate (const std::array<double, 12>& chroma, const double* profile, int tonic)
{
    double mc = 0, mp = 0;
    for (int i = 0; i < 12; ++i) { mc += chroma[(size_t) i] / 12.0; mp += profile[i] / 12.0; }
    double num = 0, dc = 0, dp = 0;
    for (int i = 0; i < 12; ++i)
    {
        const double c = chroma[(size_t) ((i + tonic) % 12)] - mc, p = profile[i] - mp;
        num += c * p; dc += c * c; dp += p * p;
    }
    return num / std::sqrt (dc * dp + 1.0e-20);
}
}

void Analyzer::prepare (double sampleRate)
{
    inRate = sampleRate > 0 ? sampleRate : 44100.0;
    step = inRate / rate;

    // 8th-order Butterworth low-pass ahead of the down-sampler
    const double qs[] = { 0.5098, 0.6013, 0.9000, 2.5629 };
    const double w = 2.0 * pi * std::min (4800.0, inRate * 0.45) / inRate;
    for (int i = 0; i < 4; ++i)
    {
        const double alpha = std::sin (w) / (2.0 * qs[i]), c = std::cos (w), a0 = 1.0 + alpha;
        auto& f = lowpass[(size_t) i];
        f.b0 = f.b2 = (1.0 - c) / 2.0 / a0;
        f.b1 = (1.0 - c) / a0;
        f.a1 = -2.0 * c / a0;
        f.a2 = (1.0 - alpha) / a0;
    }
    reset();
}

void Analyzer::reset()
{
    for (auto& f : lowpass) f.z1 = f.z2 = 0;
    ring.assign (keySize, 0.0f);
    lastMag.assign (onsetSize / 2, 0.0f);
    envelope.clear();
    bpmHistory.clear();
    chromaSum.fill (0.0);
    heldKey = -1;
    tuneRe = tuneIm = 0.0;
    phase = 0.0; previous = 0.0f;
    writePos = sinceOnset = sinceKey = sinceTempo = keyFrames = 0;
    total = 0;
    result = {};
}

void Analyzer::process (const float* mono, int numSamples)
{
    for (int i = 0; i < numSamples; ++i)
    {
        float x = std::isfinite (mono[i]) ? mono[i] : 0.0f;
        for (auto& f : lowpass) x = f.run (x);

        while (phase < 1.0)
        {
            pushInternal (previous + (float) phase * (x - previous));
            phase += step;
        }
        phase -= 1.0;
        previous = x;
    }
}

void Analyzer::pushInternal (float x)
{
    ring[(size_t) writePos] = x;
    writePos = (writePos + 1) % keySize;
    ++total;
    if (++sinceOnset >= onsetHop) { sinceOnset = 0; analyseOnset(); }
    if (++sinceKey >= keyHop && total >= keySize) { sinceKey = 0; analyseChroma(); }
    if (++sinceTempo >= (int) rate / 2) { sinceTempo = 0; updateTempo(); }
}

// Spectral flux: how much new energy appeared since the previous frame
void Analyzer::analyseOnset()
{
    static const Tables tables (onsetSize);
    const auto mag = magnitudes (ring, writePos, tables);
    float flux = 0.0f;
    for (size_t i = 1; i < mag.size(); ++i)
    {
        const float m = std::log1p (100.0f * mag[i]);
        flux += std::max (0.0f, m - lastMag[i]);
        lastMag[i] = m;
    }
    envelope.push_back (flux);
    if ((int) envelope.size() > envMax) envelope.erase (envelope.begin());
}

void Analyzer::analyseChroma()
{
    double energy = 0;
    for (float s : ring) energy += (double) s * s;
    if (std::sqrt (energy / keySize) < 0.002) return;   // ignore silence

    static const Tables tables (keySize);
    const auto mag = magnitudes (ring, writePos, tables);
    const double binHz = rate / keySize;
    const int lo = (int) (55.0 / binHz), hi = (int) (2000.0 / binHz);
    const float top = *std::max_element (mag.begin() + lo, mag.begin() + hi);
    if (top <= 0.0f) return;

    struct Peak { double midi, weight; };
    std::vector<Peak> peaks;
    for (int i = lo; i < hi; ++i)
    {
        if (mag[(size_t) i] < top * 0.02f || mag[(size_t) i] <= mag[(size_t) i - 1] || mag[(size_t) i] < mag[(size_t) i + 1])
            continue;

        // drums are broadband: keep only peaks that stand clear of their surroundings
        double local = 0; int count = 0;
        for (int k = std::max (1, i - 12); k <= i + 12; ++k, ++count) local += mag[(size_t) k];
        if (mag[(size_t) i] < 2.5 * local / count) continue;

        const double a = std::log (mag[(size_t) i - 1] + 1e-12f), b = std::log (mag[(size_t) i] + 1e-12f),
                     c = std::log (mag[(size_t) i + 1] + 1e-12f);
        const double offset = 0.5 * (a - c) / (a - 2 * b + c - 1e-12);
        const double hz = (i + offset) * binHz;
        const double midi = 69.0 + 12.0 * std::log2 (hz / 440.0);
        const double rolloff = hz > 500.0 ? std::sqrt (500.0 / hz) : 1.0;   // tame upper harmonics
        peaks.push_back ({ midi, std::sqrt (mag[(size_t) i]) * rolloff });
    }
    if (peaks.empty()) return;

    // how far the recording sits from A440, so detuned samples still land on the right note
    for (const auto& p : peaks)
    {
        const double angle = 2.0 * pi * (p.midi - std::round (p.midi));
        tuneRe += p.weight * std::cos (angle);
        tuneIm += p.weight * std::sin (angle);
    }
    const double tune = std::atan2 (tuneIm, tuneRe) / (2.0 * pi);

    std::array<double, 12> frame {};
    for (const auto& p : peaks)
    {
        const double midi = p.midi - tune;
        const int nearest = (int) std::lround (midi);
        const double closeness = std::cos (pi * (midi - nearest));
        const auto note = (size_t) (((nearest % 12) + 12) % 12);
        frame[note] += p.weight * closeness * closeness;
    }
    double sum = 0;
    for (double v : frame) sum += v;
    if (sum <= 0) return;

    // old audio fades slowly (half-life about 45 s) so a new section can take over
    const double decay = wholeFile ? 1.0 : std::pow (0.5, (keyHop / rate) / 45.0);
    for (size_t i = 0; i < 12; ++i)
        chromaSum[i] = chromaSum[i] * decay + frame[i] / sum;
    ++keyFrames;
    result.tuningHz = (float) (440.0 * std::pow (2.0, tune / 12.0));
    updateKey();
}

void Analyzer::updateKey()
{
    const double peak = *std::max_element (chromaSum.begin(), chromaSum.end());
    for (size_t i = 0; i < 12; ++i) result.chroma[i] = (float) (chromaSum[i] / (peak + 1e-12));
    if (keyFrames < 8) return;

    // Krumhansl-Kessler and Temperley key profiles, averaged
    static const double kMaj[] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double kMin[] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    static const double tMaj[] = { 5.0, 2.0, 3.5, 2.0, 4.5, 4.0, 2.0, 4.5, 2.0, 3.5, 1.5, 4.0 };
    static const double tMin[] = { 5.0, 2.0, 3.5, 4.5, 2.0, 4.0, 2.0, 4.5, 3.5, 2.0, 1.5, 4.0 };

    std::array<double, 24> score {};
    for (int k = 0; k < 12; ++k)
    {
        score[(size_t) k]      = 0.5 * (correlate (chromaSum, kMaj, k) + correlate (chromaSum, tMaj, k));
        score[(size_t) k + 12] = 0.5 * (correlate (chromaSum, kMin, k) + correlate (chromaSum, tMin, k));
    }
    int best = 0, second = -1;
    for (int i = 1; i < 24; ++i) if (score[(size_t) i] > score[(size_t) best]) best = i;
    if (heldKey >= 0 && score[(size_t) best] - score[(size_t) heldKey] < 0.015) best = heldKey;
    heldKey = best;
    for (int i = 0; i < 24; ++i)
        if (i != best && (second < 0 || score[(size_t) i] > score[(size_t) second])) second = i;

    result.key = best % 12;     result.minor = best >= 12;
    result.altKey = second % 12; result.altMinor = second >= 12;

    const double fit = std::clamp ((score[(size_t) best] - 0.4) / 0.5, 0.0, 1.0);
    const double lead = std::clamp ((score[(size_t) best] - score[(size_t) second]) / 0.12, 0.0, 1.0);
    const double enough = std::min (1.0, keyFrames / 50.0);
    result.keyConfidence = (float) ((0.55 * fit + 0.45 * lead) * enough);
}

// Autocorrelation of the onset envelope, scored over several beat multiples
void Analyzer::updateTempo()
{
    result.secondsHeard = (float) ((double) total / rate);
    const double fps = rate / onsetHop;
    const int n = (int) envelope.size();
    if (n < (int) (fps * 5.0)) return;

    // subtract a local average so only the onsets remain
    std::vector<double> e ((size_t) n), prefix ((size_t) n + 1, 0.0);
    for (int i = 0; i < n; ++i) prefix[(size_t) i + 1] = prefix[(size_t) i] + envelope[(size_t) i];
    const int half = (int) (fps * 0.2);
    for (int i = 0; i < n; ++i)
    {
        const int a = std::max (0, i - half), b = std::min (n, i + half + 1);
        e[(size_t) i] = std::max (0.0, envelope[(size_t) i] - (prefix[(size_t) b] - prefix[(size_t) a]) / (b - a));
    }
    // a little smoothing so beats that fall between frames still line up
    std::vector<double> s (e);
    for (int i = 2; i < n - 2; ++i)
        s[(size_t) i] = (e[(size_t) i - 2] + 4 * e[(size_t) i - 1] + 6 * e[(size_t) i]
                         + 4 * e[(size_t) i + 1] + e[(size_t) i + 2]) / 16.0;
    double mean = 0;
    for (double v : s) mean += v / n;
    for (double& v : s) v -= mean;

    const int maxLag = std::min (n * 3 / 4, (int) (fps * 60.0 / 60.0 * 4.0) + 4);
    std::vector<double> ac ((size_t) maxLag + 1, 0.0);
    for (int lag = 0; lag <= maxLag; ++lag)
    {
        double sum = 0;
        for (int i = lag; i < n; ++i) sum += s[(size_t) i] * s[(size_t) (i - lag)];
        ac[(size_t) lag] = sum / (n - lag);
    }
    if (ac[0] < 1e-6) { result.bpmConfidence = 0; return; }

    auto at = [&] (double lag)
    {
        const int i = (int) lag;
        if (i >= maxLag) return 0.0;
        const double f = lag - i;
        return ac[(size_t) i] * (1 - f) + ac[(size_t) i + 1] * f;
    };

    double bestBpm = 0, bestScore = 0, bestRaw = 0;
    for (double bpm = 60.0; bpm <= 200.0; bpm += 0.1)
    {
        const double lag = fps * 60.0 / bpm;
        double raw = 0, weight = 0;
        for (int m = 1; m <= 4; ++m)
            if (lag * m < maxLag) { raw += at (lag * m) / m; weight += 1.0 / m; }
        raw /= weight;
        const double octaves = std::log2 (bpm / 125.0);
        const double score = raw * std::exp (-0.5 * octaves * octaves / (0.7 * 0.7));
        if (score > bestScore) { bestScore = score; bestBpm = bpm; bestRaw = raw; }
    }

    const double confidence = std::clamp (bestRaw / ac[0] * 1.6, 0.0, 1.0);
    if (bestBpm <= 0 || confidence < 0.08) { result.bpmConfidence = (float) confidence; return; }

    // median of recent estimates stops the read-out flickering
    bpmHistory.push_back ((float) bestBpm);
    if (bpmHistory.size() > (wholeFile ? 2400u : 12u)) bpmHistory.erase (bpmHistory.begin());
    auto sorted = bpmHistory;
    std::sort (sorted.begin(), sorted.end());
    const float median = sorted[sorted.size() / 2];
    // most produced music sits on a whole number, so snap when we are very close to one
    result.bpm = std::abs (median - std::round (median)) <= 0.35f ? std::round (median) : median;
    result.bpmConfidence = (float) confidence;
}
}
