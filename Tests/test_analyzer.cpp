// Feeds synthetic loops with a known key and tempo into the analyzer.
#include "../Source/Analyzer.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static const char* names[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };

static std::vector<float> makeLoop (double sr, double bpm, int tonic, bool minor,
                                    double detuneCents, double seconds, unsigned seed)
{
    std::srand (seed);
    std::vector<float> out ((size_t) (sr * seconds), 0.0f);
    // i-iv-v-i or I-IV-V-I, one chord per bar
    const int roots[] = { 0, 5, 7, 0 };
    const double beat = 60.0 / bpm;
    for (size_t n = 0; n < out.size(); ++n)
    {
        const double t = n / sr;
        const int bar = (int) (t / (beat * 4)) % 4;
        const int third = minor ? 3 : 4;
        const double inBeat = std::fmod (t, beat), inHalf = std::fmod (t, beat / 2);
        const int notes[] = { roots[bar], roots[bar] + third, roots[bar] + 7 };
        double v = 0;
        for (int note : notes)
        {
            const double hz = 440.0 * std::pow (2.0, (60 + tonic + note - 69 + detuneCents / 100.0) / 12.0);
            for (int h = 1; h <= 4; ++h) v += 0.07 / h * std::sin (6.283185307 * hz * h * t);
        }
        const double bass = 440.0 * std::pow (2.0, (36 + tonic + roots[bar] - 69 + detuneCents / 100.0) / 12.0);
        v += 0.2 * std::sin (6.283185307 * bass * t) * std::exp (-inBeat * 4);
        v += 0.5 * std::sin (6.283185307 * (50 * inBeat + 3 * (1 - std::exp (-inBeat * 30)))) * std::exp (-inBeat * 18); // kick
        v += 0.12 * (std::rand() / (double) RAND_MAX * 2 - 1) * std::exp (-inHalf * 60);                              // hats
        out[n] = (float) (0.7 * v);
    }
    return out;
}

int main()
{
    struct Case { double sr, bpm; int tonic; bool minor; double cents; };
    const Case cases[] = {
        { 44100,  70, 0, false, 0 },  { 44100,  85, 9, true, 0 },   { 48000,  92, 2, true, 0 },
        { 48000, 100, 7, false, 0 },  { 44100, 120, 4, true, 0 },   { 96000, 128, 5, false, 0 },
        { 44100, 140, 6, true, 0 },   { 48000, 150, 10, false, 0 }, { 44100, 160, 1, true, 0 },
        { 44100, 174, 8, false, 0 },  { 44100, 110, 3, true, 30 },  { 48000, 135, 11, false, -35 },
    };
    int keyOk = 0, bpmOk = 0, bpmOctave = 0, count = 0;
    for (const auto& c : cases)
    {
        const auto audio = makeLoop (c.sr, c.bpm, c.tonic, c.minor, c.cents, 24.0, (unsigned) count++);
        dkc::Analyzer a;
        a.prepare (c.sr);
        for (size_t i = 0; i < audio.size(); i += 512)
            a.process (audio.data() + i, (int) std::min<size_t> (512, audio.size() - i));
        const auto r = a.getResult();
        const bool k = r.key == c.tonic && r.minor == c.minor;
        const bool b = std::abs (r.bpm - c.bpm) <= 1.0;
        const bool o = std::abs (r.bpm * 2 - c.bpm) <= 2.0 || std::abs (r.bpm / 2 - c.bpm) <= 1.0;
        keyOk += k; bpmOk += b; bpmOctave += (! b && o);
        std::printf ("%6.0f Hz  want %-2s %s %5.1f | got %-2s %s %6.2f  conf %.2f/%.2f  A=%.1f  %s %s\n",
                     c.sr, names[c.tonic], c.minor ? "min" : "maj", c.bpm,
                     r.key < 0 ? "--" : names[r.key], r.minor ? "min" : "maj", r.bpm,
                     r.keyConfidence, r.bpmConfidence, r.tuningHz,
                     k ? "KEY-ok" : "KEY-MISS", b ? "BPM-ok" : (o ? "BPM-half/double" : "BPM-MISS"));
    }
    dkc::Analyzer quiet;
    quiet.prepare (44100);
    std::vector<float> zeros (44100 * 10, 0.0f);
    quiet.process (zeros.data(), (int) zeros.size());
    const bool silentOk = quiet.getResult().key == -1 && quiet.getResult().bpm == 0.0f;
    std::printf ("key %d/%d, bpm %d/%d (+%d half/double), silence %s\n",
                 keyOk, count, bpmOk, count, bpmOctave, silentOk ? "ok" : "FAIL");
    return (keyOk == count && bpmOk + bpmOctave == count && silentOk) ? 0 : 1;
}
