// Runs the real processor like a host would, checks the results, and saves a picture of the UI.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cstdio>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    AutoKeyProcessor p;
    const double sr = 48000.0;
    p.setPlayConfigDetails (2, 2, sr, 512);
    p.prepareToPlay (sr, 512);

    // F# minor, 140 BPM loop: i-iv-v-i chords with a kick on each beat
    juce::AudioBuffer<float> block (2, 512);
    juce::MidiBuffer midi;
    bool untouched = true;
    const int roots[] = { 6, 11, 13, 6 };
    for (long n = 0; n < (long) (sr * 20); n += 512)
    {
        for (int i = 0; i < 512; ++i)
        {
            const double t = (double) (n + i) / sr, beat = 60.0 / 140.0, in = std::fmod (t, beat);
            const int bar = (int) (t / (beat * 4)) % 4;
            double v = 0.5 * std::sin (6.283185307 * 55 * in) * std::exp (-in * 18);
            for (int note : { roots[bar], roots[bar] + 3, roots[bar] + 7 })
                v += 0.12 * std::sin (6.283185307 * 261.6256 * std::pow (2.0, note / 12.0) * t);
            block.setSample (0, i, (float) v);
            block.setSample (1, i, (float) v);
        }
        juce::AudioBuffer<float> copy;
        copy.makeCopyOf (block);
        p.processBlock (block, midi);
        for (int i = 0; i < 512; ++i) untouched = untouched && copy.getSample (0, i) == block.getSample (0, i);
        juce::Thread::sleep (2);
    }
    juce::Thread::sleep (1500);
    const auto r = p.getResult();
    std::printf ("key=%d minor=%d bpm=%.2f passthrough=%d\n", r.key, (int) r.minor, r.bpm, (int) untouched);

    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
    if (argc > 1)
    {
        juce::File file (argv[1]);
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (image, stream);
    }
    // optional second argument: a folder for cup animation frames (4 s at 140 BPM, 20 fps)
    if (argc > 2)
        if (auto* panel = dynamic_cast<DkcPanel*> (editor->getChildComponent (0)))
            for (int frame = -80; frame < 80; ++frame)
            {
                const double since = std::fmod ((frame + 80) * 0.05, 60.0 / 140.0);
                panel->advanceAnimation (0.05f, (float) (0.12 + 0.55 * std::exp (-since * 14.0)));
                if (frame < 0) continue;
                const auto shot = editor->createComponentSnapshot ({ 624, 328, 176, 192 }, true, 2.0f);
                juce::File out = juce::File (argv[2]).getChildFile (juce::String (frame).paddedLeft ('0', 3) + ".png");
                out.deleteFile();
                juce::FileOutputStream stream (out);
                juce::PNGImageFormat().writeImageToStream (shot, stream);
            }
    editor.reset();

    juce::MemoryBlock saved;
    p.getStateInformation (saved);
    AutoKeyProcessor restored;
    restored.setStateInformation (saved.getData(), (int) saved.getSize());
    const bool stateOk = restored.getResult().key == r.key && restored.getResult().bpm == r.bpm;

    p.requestReset();
    juce::Thread::sleep (200);
    const bool resetOk = p.getResult().key == -1;

    // whole-file analysis: write the same kind of loop to a WAV and load it
    juce::TemporaryFile temp (".wav");
    {
        std::unique_ptr<juce::OutputStream> out = temp.getFile().createOutputStream();
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate (44100)
                                                    .withNumChannels (1).withBitsPerSample (16));
        juce::AudioBuffer<float> song (1, 44100 * 30);
        for (int n = 0; n < song.getNumSamples(); ++n)
        {
            const double t = n / 44100.0, beat = 60.0 / 92.0, in = std::fmod (t, beat);
            const int bar = (int) (t / (beat * 4)) % 4, chord[] = { 2, 7, 9, 2 };
            double v = 0.5 * std::sin (6.283185307 * 55 * in) * std::exp (-in * 18);
            for (int note : { chord[bar], chord[bar] + 3, chord[bar] + 7 })
                v += 0.12 * std::sin (6.283185307 * 261.6256 * std::pow (2.0, note / 12.0) * t);
            song.setSample (0, n, (float) v);
        }
        writer->writeFromAudioSampleBuffer (song, 0, song.getNumSamples());
    }
    auto waitForFile = [&p] { for (int i = 0; i < 1000 && p.getFileProgress() >= 0; ++i) juce::Thread::sleep (20); };
    p.analyseFile (temp.getFile());
    waitForFile();
    const auto f = p.getResult();
    const bool fileOk = f.key == 2 && f.minor && std::abs (f.bpm - 92.0f) < 1.0f;
    juce::TemporaryFile bad (".wav");
    bad.getFile().replaceWithText ("not audio");
    p.analyseFile (bad.getFile());
    waitForFile();
    const bool badOk = p.getResult().key == -1 && p.getFileMessage().startsWith ("Cannot read");
    p.analyseFile (temp.getFile());
    p.requestReset();                         // cancel while running
    juce::Thread::sleep (500);
    const bool cancelOk = p.getResult().key == -1;
    std::printf ("file key=%d minor=%d bpm=%.2f ok=%d bad=%d cancel=%d\n", f.key, (int) f.minor, f.bpm,
                 (int) fileOk, (int) badOk, (int) cancelOk);

    p.releaseResources();
    std::printf ("state=%d reset=%d\n", (int) stateOk, (int) resetOk);
    return (r.key == 6 && r.minor && std::abs (r.bpm - 140.0f) < 1.0f && untouched && stateOk && resetOk && fileOk && badOk && cancelOk) ? 0 : 1;
}
