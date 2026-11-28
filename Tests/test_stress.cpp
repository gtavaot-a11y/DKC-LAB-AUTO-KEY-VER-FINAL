// Harder material than test_analyzer: varied progressions, 808s, trap and swing drums, noise, detuning.
// Prints accuracy figures. These are synthetic and do not predict accuracy on real songs.
#include "../Source/Analyzer.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

int main()
{
    uint32_t state = 12345;
    auto rnd = [&state] { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state / 4294967296.0; };

    const int majorScale[] = { 0, 2, 4, 5, 7, 9, 11 }, minorScale[] = { 0, 2, 3, 5, 7, 8, 10 };
    // chord roots as scale degrees
    const int majorProg[][4] = { { 0, 4, 5, 3 }, { 0, 3, 4, 0 }, { 0, 5, 3, 4 }, { 0, 3, 0, 4 } };
    const int minorProg[][4] = { { 0, 5, 2, 6 }, { 0, 3, 4, 0 }, { 0, 5, 3, 4 }, { 0, 6, 5, 6 } };

    const int total = 96;
    int exact = 0, related = 0, bpmExact = 0, bpmOctave = 0;
    for (int n = 0; n < total; ++n)
    {
        const double sr = 44100, bpm = std::floor (70 + rnd() * 100);
        const int tonic = (int) (rnd() * 12);
        const bool minor = n % 2;
        const int style = (n / 2) % 3;            // 0 straight, 1 trap half-time, 2 swing
        const int prog = (n / 6) % 4;
        const double cents = (rnd() - 0.5) * 40, noise = 0.005 + rnd() * 0.03;
        const int* scale = minor ? minorScale : majorScale;
        const double beat = 60.0 / bpm, tune = std::pow (2.0, cents / 1200.0);
        std::vector<int> melody (512);
        for (auto& m : melody) m = (int) (rnd() * 7);

        std::vector<float> audio ((size_t) (sr * 30));
        double phase808 = 0;
        for (size_t i = 0; i < audio.size(); ++i)
        {
            const double t = i / sr, beats = t / beat;
            const int bar = (int) (beats / 4), degree = (minor ? minorProg : majorProg)[prog][bar % 4];
            auto hz = [&] (int d, int octave)
            {
                const int semis = tonic + scale[d % 7] + 12 * (d / 7 + octave);
                return 261.6256 * tune * std::pow (2.0, semis / 12.0);
            };
            double v = 0;
            for (int k : { 0, 2, 4 })
                for (int h = 1; h <= 5; ++h) v += 0.045 / (h * h) * std::sin (6.283185307 * hz (degree + k, 0) * h * t);
            const int step = (int) (beats * 2);
            const double inStep = (beats * 2 - step) * beat / 2;
            v += 0.08 * std::sin (6.283185307 * hz (melody[(size_t) step % 512], 1) * t) * std::exp (-inStep * 5);

            const double inBeat = std::fmod (t, beat), inBar = std::fmod (t, beat * 4);
            phase808 += 6.283185307 * hz (degree, -2) / sr;
            double kickAge = inBeat, snareAge = 99, hatAge;
            if (style == 1)                       // trap: sparse kick, snare on beat 3, fast hats
            {
                kickAge = inBar >= 2.5 * beat ? inBar - 2.5 * beat : inBar;
                if (inBar >= 2 * beat) snareAge = inBar - 2 * beat;
                hatAge = std::fmod (t, beat / 2);
            }
            else
            {
                const int b = (int) (inBar / beat);
                if (b == 1 || b == 3) snareAge = inBeat;
                if (style == 2) hatAge = inBeat >= beat * 2 / 3 ? inBeat - beat * 2 / 3 : inBeat;
                else            hatAge = std::fmod (t, beat / 2);
            }
            v += 0.22 * std::tanh (1.5 * std::sin (phase808)) * std::exp (-kickAge * 2.5);
            v += 0.4 * std::sin (6.283185307 * (50 * kickAge + 3 * (1 - std::exp (-kickAge * 30)))) * std::exp (-kickAge * 16);
            v += 0.25 * (rnd() * 2 - 1) * std::exp (-snareAge * 22);
            v += 0.08 * (rnd() * 2 - 1) * std::exp (-hatAge * 70);
            v += noise * (rnd() * 2 - 1);
            audio[i] = (float) (0.7 * v);
        }
        dkc::Analyzer a;
        a.prepare (sr);
        a.process (audio.data(), (int) audio.size());
        const auto r = a.getResult();
        const bool k = r.key == tonic && r.minor == minor;
        const bool rel = ! k && r.key == (tonic + (minor ? 3 : 9)) % 12 && r.minor != minor;
        const bool b = std::abs (r.bpm - bpm) <= 1.0;
        const bool o = ! b && (std::abs (r.bpm * 2 - bpm) <= 2.0 || std::abs (r.bpm / 2 - bpm) <= 1.0);
        exact += k; related += rel; bpmExact += b; bpmOctave += o;
        if (! k || ! (b || o))
            std::printf ("case %2d style %d prog %d: key %d%c got %d%c | bpm %.0f got %.2f\n",
                         n, style, prog, tonic, minor ? 'm' : 'M', r.key, r.minor ? 'm' : 'M', bpm, r.bpm);
    }
    std::printf ("KEY exact %d/%d, relative mix-ups %d | BPM within 1: %d/%d, half/double %d\n",
                 exact, total, related, bpmExact, total, bpmOctave);
}
