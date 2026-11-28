// DKC Lab: Auto Key - key and tempo detection (plain C++17, no JUCE).
#pragma once
#include <array>
#include <complex>
#include <vector>

namespace dkc
{
struct Result
{
    int   key = -1;               // 0..11 = C..B, -1 = not enough audio yet
    bool  minor = false;
    float keyConfidence = 0.0f;   // 0..1, a guide only, not a probability
    int   altKey = -1;            // second-best guess
    bool  altMinor = false;
    float tuningHz = 440.0f;      // estimated reference pitch of A4
    float bpm = 0.0f;             // 0 = no steady tempo found yet
    float bpmConfidence = 0.0f;
    std::array<float, 12> chroma {};  // 0..1, C first
    float secondsHeard = 0.0f;
};

class Analyzer
{
public:
    void prepare (double inputSampleRate);
    void reset();
    void setWholeFileMode (bool shouldUse) { wholeFile = shouldUse; }   // weigh all audio equally
    void process (const float* mono, int numSamples);   // not for the audio thread
    Result getResult() const { return result; }

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float run (float x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return (float) y;
        }
    };

    void pushInternal (float x);
    void analyseOnset();
    void analyseChroma();
    void updateKey();
    void updateTempo();

    static constexpr double rate = 11025.0;
    static constexpr int onsetSize = 512, onsetHop = 64;
    static constexpr int keySize = 8192, keyHop = 2048;
    static constexpr int envMax = 2756;     // about 16 s of onset envelope

    double inRate = 44100.0, step = 4.0, phase = 0.0;
    float previous = 0.0f;
    std::array<Biquad, 4> lowpass;

    std::vector<float> ring;                // last keySize samples at 'rate'
    int writePos = 0, sinceOnset = 0, sinceKey = 0, sinceTempo = 0;
    long long total = 0;

    std::vector<float> lastMag, envelope;
    std::array<double, 12> chromaSum {};
    int heldKey = -1;                        // 0..23, only changes on a clear win
    bool wholeFile = false;
    double tuneRe = 0.0, tuneIm = 0.0;
    int keyFrames = 0;
    std::vector<float> bpmHistory;

    Result result;
};
}
