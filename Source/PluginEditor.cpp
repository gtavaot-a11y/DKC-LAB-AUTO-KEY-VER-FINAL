#include "PluginEditor.h"

namespace
{
const juce::Colour night (0xff04120c), forest (0xff0b2e20), card (0xcc07190f), emerald (0xff35e6a0),
                   purple (0xff9b4dff), lilac (0xffcfa8ff), mist (0xff8fb5a4), white (0xfff2fff8);

const char* const noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

juce::Font font (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
}

void text (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, float size, juce::Colour colour,
           bool bold = false, juce::Justification just = juce::Justification::centredLeft)
{
    g.setColour (colour);
    g.setFont (font (size, bold));
    g.drawText (s, r, just, false);
}

void panelBox (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (card);
    g.fillRoundedRectangle (r, 14.0f);
    g.setGradientFill ({ emerald.withAlpha (0.55f), r.getX(), r.getY(), purple.withAlpha (0.75f), r.getRight(), r.getBottom(), false });
    g.drawRoundedRectangle (r, 14.0f, 1.4f);
}

void bar (juce::Graphics& g, juce::Rectangle<float> r, float amount)
{
    g.setColour (white.withAlpha (0.08f));
    g.fillRoundedRectangle (r, r.getHeight() / 2);
    if (amount <= 0.01f) return;
    g.setGradientFill ({ purple, r.getX(), 0, emerald, r.getRight(), 0, false });
    g.fillRoundedRectangle (r.withWidth (juce::jmax (r.getHeight(), r.getWidth() * juce::jmin (1.0f, amount))), r.getHeight() / 2);
}

juce::String camelot (int key, bool minor)
{
    const int major = minor ? (key + 3) % 12 : key;
    return juce::String ((major * 7 + 7) % 12 + 1) + (minor ? "A" : "B");
}

juce::String keyName (int key, bool minor) { return juce::String (noteNames[key]) + (minor ? " minor" : " major"); }
}

void DkcLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    if (b.getToggleState() || down)
        g.setGradientFill ({ purple, 0, 0, juce::Colour (0xff5a22b0), 0, r.getBottom(), false });
    else
        g.setColour (over ? forest.brighter (0.25f) : forest);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (b.getToggleState() ? lilac : emerald.withAlpha (0.6f));
    g.drawRoundedRectangle (r, 8.0f, 1.2f);
}

void DkcLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    text (g, b.getButtonText(), b.getLocalBounds().toFloat(), 14.0f, white, true, juce::Justification::centred);
}

DkcPanel::DkcPanel (AutoKeyProcessor& p) : processor (p)
{
    setLookAndFeel (&look);
    for (auto* b : { &half, &normal, &twice, &holdButton, &resetButton, &copyButton, &openButton }) addAndMakeVisible (b);
    openButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose a song or loop", juce::File(), "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& c)
                              {
                                  if (c.getResult().existsAsFile()) processor.analyseFile (c.getResult());
                              });
    };

    modeAttachment = std::make_unique<juce::ParameterAttachment> (*processor.params.getParameter ("tempoMode"),
        [this] (float v)
        {
            mode = juce::roundToInt (v);
            half.setToggleState (mode == 0, juce::dontSendNotification);
            normal.setToggleState (mode == 1, juce::dontSendNotification);
            twice.setToggleState (mode == 2, juce::dontSendNotification);
            repaint();
        });
    half.onClick   = [this] { modeAttachment->setValueAsCompleteGesture (0.0f); };
    normal.onClick = [this] { modeAttachment->setValueAsCompleteGesture (1.0f); };
    twice.onClick  = [this] { modeAttachment->setValueAsCompleteGesture (2.0f); };
    modeAttachment->sendInitialUpdate();

    holdButton.setClickingTogglesState (true);
    holdAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.params, "hold", holdButton);
    resetButton.onClick = [this] { processor.requestReset(); };
    copyButton.onClick = [this]
    {
        juce::StringArray parts;
        if (result.key >= 0) parts.add (keyName (result.key, result.minor));
        if (result.bpm > 0)  parts.add (juce::String (shownBpm(), 1) + " BPM");
        if (parts.isEmpty()) return;
        juce::SystemClipboard::copyTextToClipboard (parts.joinIntoString (", "));
        copiedTicks = 30;
    };

    result = processor.getResult();
    startTimerHz (30);
}

DkcPanel::~DkcPanel() { setLookAndFeel (nullptr); }

void DkcPanel::resized()
{
    half.setBounds (499, 270, 62, 30);
    normal.setBounds (567, 270, 62, 30);
    twice.setBounds (635, 270, 62, 30);
    holdButton.setBounds (440, 26, 90, 32);
    resetButton.setBounds (540, 26, 90, 32);
    copyButton.setBounds (640, 26, 136, 32);
    openButton.setBounds (668, 64, 108, 20);
}

void DkcPanel::timerCallback()
{
    result = processor.getResult();
    advanceAnimation (1.0f / 30.0f, processor.level.exchange (0.0f));
    if (copiedTicks > 0) --copiedTicks;
    copyButton.setButtonText (copiedTicks > 0 ? "COPIED" : "COPY");
    repaint();
}

bool DkcPanel::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;aif;aiff;mp3;flac;ogg");
}

void DkcPanel::filesDropped (const juce::StringArray& files, int, int)
{
    dragging = false;
    if (isInterestedInFileDrag (files)) processor.analyseFile (juce::File (files[0]));
    repaint();
}

void DkcPanel::advanceAnimation (float seconds, float inputLevel)
{
    time += seconds;
    meter = juce::jmax (inputLevel, meter * 0.86f);
    // a hit is a sudden jump above the recent average, so the cup bounces on drums
    const float hit = juce::jlimit (0.0f, 1.0f, (inputLevel - average * 1.15f) * 4.0f);
    average += (inputLevel - average) * 0.12f;
    bounce = juce::jmax (hit, bounce * 0.78f);
    energy += (juce::jmin (1.0f, meter * 2.0f) - energy) * 0.2f;
}

float DkcPanel::shownBpm() const { return result.bpm * (mode == 0 ? 0.5f : mode == 2 ? 2.0f : 1.0f); }

void DkcPanel::paint (juce::Graphics& g)
{
    const auto all = getLocalBounds().toFloat();
    g.setGradientFill ({ forest, 0, 0, night, all.getWidth() * 0.45f, all.getHeight(), false });
    g.fillAll();
    auto glow = [&g] (juce::Point<float> c, float radius, juce::Colour colour)
    {
        g.setGradientFill ({ colour, c.x, c.y, colour.withAlpha (0.0f), c.x + radius, c.y, true });
        g.fillEllipse (c.x - radius, c.y - radius, radius * 2, radius * 2);
    };
    glow ({ 750, 450 }, 330, purple.withAlpha (0.50f));
    glow ({ 40, 20 }, 260, emerald.withAlpha (0.14f));

    text (g, "DKC LAB:", { 28, 14, 200, 20 }, 17.0f, emerald, true);
    g.setGradientFill ({ white, 28, 0, lilac, 270, 0, false });
    g.setFont (font (36.0f, true));
    g.drawText ("AUTO KEY", juce::Rectangle<float> (27, 32, 280, 40), juce::Justification::centredLeft, false);

    const bool held = holdButton.getToggleState();
    const bool hearing = meter > 0.003f;
    g.setColour (held ? lilac : hearing ? emerald : mist.withAlpha (0.5f));
    g.fillEllipse (304, 38, 10, 10);
    text (g, held ? "HELD" : hearing ? "LISTENING" : "WAITING FOR AUDIO", { 322, 33, 170, 20 }, 13.0f, mist, true);
    bar (g, { 304, 56, 120, 6 }, meter > 0.0f ? juce::jmap (juce::Decibels::gainToDecibels (meter, -60.0f), -60.0f, 0.0f, 0.0f, 1.0f) : 0.0f);

    drawKey (g, { 24, 88, 380, 250 });
    drawTempo (g, { 420, 88, 356, 250 });
    drawNotes (g, { 24, 354, 600, 142 });
    drawCup (g, { 640, 346, 140, 162 });

    const float progress = processor.getFileProgress();
    const auto message = processor.getFileMessage();
    const auto status = progress >= 0 ? "Analysing " + juce::String (juce::roundToInt (progress * 100)) + "%  " + message
                                      : message.isNotEmpty() ? "File: " + message
                                                             : juce::String ("Drop a song or loop here");
    text (g, status, { 304, 66, 354, 18 }, 12.0f, lilac, false);

    if (dragging)
    {
        g.fillAll (night.withAlpha (0.85f));
        g.setColour (emerald);
        g.drawRoundedRectangle (all.reduced (16), 18.0f, 3.0f);
        text (g, "DROP TO ANALYSE", all, 34.0f, white, true, juce::Justification::centred);
    }
}

void DkcPanel::drawKey (juce::Graphics& g, juce::Rectangle<float> r)
{
    panelBox (g, r);
    auto in = r.reduced (20, 14);
    text (g, "KEY", in.removeFromTop (18), 13.0f, mist, true);
    const bool found = result.key >= 0;

    auto big = in.removeFromTop (92);
    text (g, found ? noteNames[result.key] : "--", big.removeFromLeft (180), 86.0f, white, true);
    text (g, found ? (result.minor ? "MINOR" : "MAJOR") : "play a loop", big.removeFromTop (60).withTrimmedTop (22), 24.0f, emerald, true);
    if (found) text (g, "Camelot " + camelot (result.key, result.minor), big, 18.0f, lilac, true);

    juce::String relative = "-", second = "-", scale = "-";
    if (found)
    {
        relative = keyName ((result.key + (result.minor ? 3 : 9)) % 12, ! result.minor);
        if (result.altKey >= 0) second = keyName (result.altKey, result.altMinor);
        const int majorSteps[] = { 0, 2, 4, 5, 7, 9, 11 }, minorSteps[] = { 0, 2, 3, 5, 7, 8, 10 };
        juce::StringArray notes;
        for (int i = 0; i < 7; ++i)
            notes.add (noteNames[(result.key + (result.minor ? minorSteps[i] : majorSteps[i])) % 12]);
        scale = notes.joinIntoString ("  ");
    }
    auto row = [&] (const juce::String& label, const juce::String& value)
    {
        auto line = in.removeFromTop (22);
        text (g, label, line.removeFromLeft (100), 13.0f, mist);
        text (g, value, line, 14.0f, white, true);
    };
    row ("Scale", scale);
    row ("Relative", relative);
    row ("Also check", second);
    row ("Tuning", "A = " + juce::String (result.tuningHz, 1) + " Hz");
    auto line = in.removeFromBottom (14);
    text (g, "Confidence", line.removeFromLeft (100), 13.0f, mist);
    bar (g, line.withSizeKeepingCentre (line.getWidth(), 7), result.keyConfidence);
}

void DkcPanel::drawTempo (juce::Graphics& g, juce::Rectangle<float> r)
{
    panelBox (g, r);
    auto in = r.reduced (20, 14);
    text (g, "BPM", in.removeFromTop (18), 13.0f, mist, true);
    text (g, result.bpm > 0 ? juce::String (shownBpm(), 1) : juce::String ("--"),
          in.removeFromTop (108), 96.0f, white, true, juce::Justification::centred);
    const float host = processor.hostBpm.load();
    text (g, host > 0 ? "Project tempo: " + juce::String (host, 1) : juce::String ("Project tempo: not reported"),
          in.removeFromTop (22), 14.0f, lilac, false, juce::Justification::centred);
    auto line = in.removeFromBottom (14);
    text (g, "Confidence", line.removeFromLeft (100), 13.0f, mist);
    bar (g, line.withSizeKeepingCentre (line.getWidth(), 7), result.bpmConfidence);
}

void DkcPanel::drawNotes (juce::Graphics& g, juce::Rectangle<float> r)
{
    panelBox (g, r);
    auto in = r.reduced (20, 12);
    text (g, "NOTE ENERGY", in.removeFromTop (18), 13.0f, mist, true);
    auto labels = in.removeFromBottom (20);
    const float w = in.getWidth() / 12.0f;
    for (int i = 0; i < 12; ++i)
    {
        const auto column = juce::Rectangle<float> (in.getX() + w * (float) i, in.getY() + 4, w, in.getHeight() - 6).reduced (7, 0);
        g.setColour (white.withAlpha (0.06f));
        g.fillRoundedRectangle (column, 4.0f);
        const float h = column.getHeight() * result.chroma[(size_t) i];
        const bool tonic = i == result.key;
        if (h > 1.0f)
        {
            g.setGradientFill ({ tonic ? lilac : emerald, 0, column.getY(), tonic ? purple : juce::Colour (0xff12694a), 0, column.getBottom(), false });
            g.fillRoundedRectangle (column.withTop (column.getBottom() - h), 4.0f);
        }
        text (g, noteNames[i], { in.getX() + w * (float) i, labels.getY(), w, labels.getHeight() }, 13.0f,
              tonic ? lilac : mist, true, juce::Justification::centred);
    }
}

// Double foam cup with purple lean. It idles gently and reacts to the music.
void DkcPanel::drawCup (juce::Graphics& g, juce::Rectangle<float> r)
{
    const float cx = r.getCentreX(), top = r.getY() + 48, bottom = r.getBottom() - 8;
    const juce::Colour foam (0xfff4f1ea), shade (0xffc9c3d6), drink (0xff7b2cd6);
    const float tau = juce::MathConstants<float>::twoPi;
    auto cycle = [this] (float perSecond, float offset) { return std::fmod (time * perSecond + offset, 1.0f); };

    // pulsing halo behind the cup
    const float haloSize = 66.0f + energy * 10.0f + bounce * 8.0f;
    g.setGradientFill ({ juce::Colour (0xffb66bff).withAlpha (0.20f + 0.25f * energy + 0.12f * bounce), cx, top + 35,
                         juce::Colour (0x00b66bff), cx + haloSize, top + 35, true });
    g.fillEllipse (cx - haloSize, top + 35 - haloSize, haloSize * 2, haloSize * 2);

    const float shadow = 104.0f + bounce * 12.0f;
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (cx - shadow / 2, bottom - 7, shadow, 14);

    // everything below squashes and sways from the base of the cup
    juce::Graphics::ScopedSaveState saved (g);
    g.addTransform (juce::AffineTransform::translation (-cx, -bottom)
                        .scaled (1.0f + 0.07f * bounce, 1.0f - 0.07f * bounce)
                        .rotated (std::sin (time * tau * 0.25f) * (0.018f + 0.03f * energy))
                        .translated (cx, bottom));

    auto body = [&] (float yTop, float yBottom, float halfTop, float halfBottom)
    {
        juce::Path p;
        p.startNewSubPath (cx - halfTop, yTop);
        p.lineTo (cx + halfTop, yTop);
        p.lineTo (cx + halfBottom, yBottom - 5);
        p.quadraticTo (cx, yBottom + 5, cx - halfBottom, yBottom - 5);
        p.closeSubPath();
        g.setGradientFill ({ foam, cx - halfTop * 0.4f, 0, shade, cx + halfTop, 0, false });
        g.fillPath (p);
    };
    body (top + 14, bottom, 47, 32);        // outer cup
    body (top, bottom - 28, 46, 38);        // inner cup stacked on top

    g.setColour (shade.darker (0.15f));
    g.drawLine (cx - 38, bottom - 30, cx + 38, bottom - 30, 1.5f);

    const juce::Rectangle<float> rim (cx - 49, top - 11, 98, 22);
    g.setColour (foam);
    g.fillEllipse (rim);
    const auto surface = rim.reduced (6, 4);
    g.setGradientFill ({ juce::Colour (0xffb66bff), cx - 30, surface.getY(), drink.darker (0.35f), cx + 34, surface.getBottom(), false });
    g.fillEllipse (surface);

    for (int i = 0; i < 2; ++i)             // swirls circling on the surface
    {
        const float start = time * tau * 0.25f + (float) i * juce::MathConstants<float>::pi;
        juce::Path swirl;
        swirl.addCentredArc (cx, top, 31.0f - 11.0f * (float) i, 4.8f - 1.8f * (float) i, 0.0f, start, start + 2.2f, true);
        g.setColour (lilac.withAlpha (0.55f));
        g.strokePath (swirl, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    for (int i = 0; i < 3; ++i)             // ice cubes bob, and jump on hits
    {
        const float x = cx - 27.0f + 19.0f * (float) i + std::sin (time * tau * 0.25f + (float) i * 2.0f) * 2.5f;
        const float y = top - 7.0f + std::sin (time * tau * 0.5f + (float) i * 2.1f) * 1.8f
                        - bounce * (4.0f + 2.0f * (float) (i % 2));
        juce::Path cube;
        cube.addRoundedRectangle (x, y, 14.0f, 10.0f, 2.5f);
        cube.applyTransform (juce::AffineTransform::rotation (-0.35f + 0.3f * (float) i
                                 + std::sin (time * tau * 0.25f + (float) i) * 0.25f, x + 7, y + 5));
        g.setColour (lilac.withAlpha (0.65f));
        g.fillPath (cube);
        g.setColour (white.withAlpha (0.75f));
        g.strokePath (cube, juce::PathStrokeType (1.0f));
    }

    const float sway = std::sin (time * tau * 0.5f) * 2.0f + bounce * 4.0f;
    juce::Path straw;
    straw.startNewSubPath (cx + 12, top);
    straw.lineTo (cx + 33 + sway, r.getY() + 12);
    straw.lineTo (cx + 52 + sway, r.getY() + 8 + sway * 0.5f);
    g.setColour (emerald);
    g.strokePath (straw, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // drip: stretches down from the rim, then a drop breaks off and falls
    const float drip = cycle (0.5f, 0.0f);
    const float stretch = juce::jmin (1.0f, drip / 0.65f);
    const float length = 14.0f + 16.0f * stretch;
    g.setColour (drink);
    g.fillRoundedRectangle (cx - 31, top + 7, 7, length, 3.5f);
    g.fillEllipse (cx - 32.5f, top + length, 10, 11);
    if (drip > 0.65f)
    {
        const float fall = (drip - 0.65f) / 0.35f;
        const float y = top + 36.0f + fall * fall * (bottom - top - 40.0f);
        g.setColour (drink.withAlpha (1.0f - 0.4f * fall));
        g.fillEllipse (cx - 31.0f, y, 7, 9);
    }

    const juce::Rectangle<float> badge (cx - 25, top + 45, 50, 20);
    g.setColour (forest);
    g.fillRoundedRectangle (badge, 5.0f);
    g.setColour (emerald.withAlpha (juce::jmin (1.0f, energy * 0.4f + bounce)));
    g.drawRoundedRectangle (badge, 5.0f, 1.5f);
    text (g, "DKC", badge, 14.0f, emerald, true, juce::Justification::centred);

    for (int i = 0; i < 8; ++i)             // bubbles, bigger and brighter with the music
    {
        const float t = cycle (0.25f * (float) (1 + i % 2), 0.37f * (float) i);
        const float x = cx - 34.0f + (float) ((i * 29) % 62) + std::sin (time * tau * 0.5f + (float) i) * 3.0f;
        const float size = 3.0f + (float) (i % 3) * 1.5f + energy * 2.0f;
        g.setColour (lilac.withAlpha ((1.0f - t) * (0.45f + 0.5f * energy)));
        g.drawEllipse (x, top - 8.0f - t * 46.0f, size, size, 1.3f);
    }

    if (energy > 0.02f)                     // music notes float up while audio plays
        for (int i = 0; i < 3; ++i)
        {
            const float t = cycle (0.5f, (float) i / 3.0f);
            const float x = cx - 44.0f + 24.0f * (float) i + std::sin (t * tau + (float) i) * 6.0f;
            const float y = top - 14.0f - t * 36.0f;
            g.setColour ((i % 2 == 0 ? emerald : lilac).withAlpha (std::sin (t * juce::MathConstants<float>::pi) * juce::jmin (1.0f, energy * 1.5f)));
            g.fillEllipse (x, y, 7.0f, 5.5f);
            g.fillRect (x + 5.4f, y - 11.0f, 1.6f, 14.0f);
            g.drawLine (x + 6.2f, y - 11.0f, x + 11.0f, y - 7.0f, 2.0f);
        }
}

AutoKeyEditor::AutoKeyEditor (AutoKeyProcessor& p) : AudioProcessorEditor (p), panel (p)
{
    addAndMakeVisible (panel);
    setResizable (true, true);
    setResizeLimits (600, 390, 1600, 1040);
    getConstrainer()->setFixedAspectRatio (800.0 / 520.0);
    setSize (800, 520);
}

void AutoKeyEditor::resized()
{
    panel.setTransform ({});
    panel.setBounds (0, 0, 800, 520);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / 800.0f));
}
