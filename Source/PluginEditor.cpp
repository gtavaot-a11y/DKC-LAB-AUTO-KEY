#include "PluginEditor.h"

namespace {
    const juce::Colour bgDark { 0xff050d09 }, green { 0xff0f3d24 }, neon { 0xff2dff8f },
                       purple { 0xff9b30ff }, deepPurple { 0xff4b0f8a };
    const char* camMaj[12] = { "8B","3B","10B","5B","12B","7B","2B","9B","4B","11B","6B","1B" };
    const char* camMin[12] = { "5A","12A","7A","2A","9A","4A","11A","6A","1A","8A","3A","10A" };

    juce::String modeName (int k) { return k < 12 ? "MAJOR" : "MINOR"; }
    juce::String notesOf (int k)
    {
        juce::String s; const auto m = dkc::scaleMask (k);
        for (int i = 0; i < 12; ++i) { const int pc = (k % 12 + i) % 12; if ((m >> pc) & 1) s << dkc::noteName (pc) << " "; }
        return s.trim();
    }
}

void DKCEditor::DragPad::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1);
    g.setColour (deepPurple.withAlpha (0.6f)); g.fillRoundedRectangle (b, 6);
    g.setColour (purple); g.drawRoundedRectangle (b, 6, 1.5f);
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText ("DRAG MIDI", getLocalBounds(), juce::Justification::centred);
}

void DKCEditor::DragPad::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 5 || ! getFile) return;
    const auto f = getFile();
    if (f.existsAsFile())
    {
        dragging = true;
        juce::DragAndDropContainer::performExternalDragDropOfFiles (juce::StringArray (f.getFullPathName()), false, this);
    }
}

DKCEditor::DKCEditor (DKCProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setSize (560, 390);
    for (auto* b : { &resetBtn, &lockBtn, &midiBtn, &copyBtn, &halfBtn, &dblBtn })
    {
        addAndMakeVisible (*b);
        b->setColour (juce::TextButton::buttonColourId, green.brighter (0.1f));
        b->setColour (juce::TextButton::buttonOnColourId, purple);
        b->setColour (juce::TextButton::textColourOffId, neon);
        b->setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    }
    lockBtn.setClickingTogglesState (true);
    midiBtn.setClickingTogglesState (true);
    resetBtn.setBounds (24, 334, 62, 28);  lockBtn.setBounds (92, 334, 62, 28);
    midiBtn.setBounds (160, 334, 78, 28);  copyBtn.setBounds (244, 334, 78, 28);
    halfBtn.setBounds (236, 234, 40, 24);  dblBtn.setBounds (282, 234, 40, 24);
    resetBtn.onClick = [this] { proc.bpmMul = 1.f; proc.requestReset(); };
    lockBtn.onClick  = [this] { proc.analyzer.locked = lockBtn.getToggleState(); };
    midiBtn.onClick  = [this] { proc.midiOut = midiBtn.getToggleState(); };
    halfBtn.onClick  = [this] { proc.bpmMul = std::max (0.25f, proc.bpmMul.load() * 0.5f); };
    dblBtn.onClick   = [this] { proc.bpmMul = std::min (4.0f,  proc.bpmMul.load() * 2.0f); };
    copyBtn.onClick  = [this] { juce::SystemClipboard::copyTextToClipboard (keySummary()); };
    addAndMakeVisible (dragPad);
    dragPad.setBounds (328, 334, 100, 28);
    dragPad.getFile = [this] { return makeScaleMidi(); };
    startTimerHz (30);
}

juce::String DKCEditor::keySummary() const
{
    const int k = proc.analyzer.key.load();
    if (k < 0) return "No key detected yet";
    const int r = Analyzer::relative (k);
    return juce::String (dkc::noteName (k % 12)) + " " + modeName (k).toLowerCase()
         + " (" + dkc::noteName (r % 12) + " " + modeName (r).toLowerCase() + ") | notes: " + notesOf (k)
         + " | " + juce::String (proc.analyzer.bpm.load() * proc.bpmMul.load(), 1) + " BPM";
}

juce::File DKCEditor::makeScaleMidi() const
{
    const int k = proc.analyzer.key.load();
    if (k < 0) return {};
    const auto mask = dkc::scaleMask (k);
    juce::MidiMessageSequence seq;
    for (int pc = 0; pc < 12; ++pc)
        for (int o = 4; o <= 6; ++o)
            if ((mask >> pc) & 1)
            {
                auto on  = juce::MidiMessage::noteOn  (1, o * 12 + pc, (juce::uint8) 100); on.setTimeStamp (0);
                auto off = juce::MidiMessage::noteOff (1, o * 12 + pc, (juce::uint8) 0);   off.setTimeStamp (1920);
                seq.addEvent (on); seq.addEvent (off);
            }
    seq.updateMatchedPairs();
    juce::MidiFile mf; mf.setTicksPerQuarterNote (480); mf.addTrack (seq);
    auto name = juce::String ("DKC_") + dkc::noteName (k % 12) + "_" + modeName (k) + "_scale.mid";
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name.replace ("#", "sharp"));
    f.deleteFile();
    juce::FileOutputStream os (f);
    if (os.openedOk()) mf.writeTo (os);
    return f;
}

void DKCEditor::drawCup (juce::Graphics& g, juce::Rectangle<float> r)
{
    const float x = r.getX(), w = r.getWidth(), y = r.getY(), h = r.getHeight();
    const float lidY = y + 0.18f * h, top = lidY + 0.07f * h, bot = y + h, inset = 0.16f * w;
    auto edgeL = [&] (float yy) { return x + inset * (yy - top) / (bot - top); };
    auto edgeR = [&] (float yy) { return x + w - inset * (yy - top) / (bot - top); };

    g.setGradientFill (juce::ColourGradient (purple.withAlpha (0.45f), x + w / 2, bot, purple.withAlpha (0.f), x + w / 2, bot - h * 0.5f, true));
    g.fillEllipse (x - w * 0.4f, bot - h * 0.2f, w * 1.8f, h * 0.4f);
    g.setColour (neon); g.drawLine (x + 0.62f * w, lidY, x + 0.80f * w, y, 3.0f);

    juce::Path body;
    body.startNewSubPath (x, top); body.lineTo (x + w, top);
    body.lineTo (edgeR (bot), bot); body.lineTo (edgeL (bot), bot); body.closeSubPath();
    g.setColour (juce::Colours::white.withAlpha (0.14f)); g.fillPath (body);

    const float liqTop = top + (bot - top) * 0.22f;
    juce::Path liq;
    liq.startNewSubPath (edgeL (liqTop), liqTop); liq.lineTo (edgeR (liqTop), liqTop);
    liq.lineTo (edgeR (bot), bot); liq.lineTo (edgeL (bot), bot); liq.closeSubPath();
    g.setGradientFill (juce::ColourGradient (purple, x, liqTop, deepPurple, x, bot, false)); g.fillPath (liq);
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.fillRoundedRectangle (edgeL (liqTop) + 3, liqTop, edgeR (liqTop) - edgeL (liqTop) - 6, 3.0f, 1.5f);
    g.setColour (neon.withAlpha (0.8f)); g.strokePath (body, juce::PathStrokeType (1.6f));
    g.setColour (juce::Colours::white.withAlpha (0.85f));
    g.fillRoundedRectangle (x - 0.06f * w, lidY, w * 1.12f, 0.07f * h, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.8f)); g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("DKC", juce::Rectangle<float> (x, top + (bot - top) * 0.45f, w, 16.0f), juce::Justification::centred);
}

void DKCEditor::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (green, 0, 0, bgDark, b.getWidth(), b.getHeight(), false)); g.fillAll();
    g.setGradientFill (juce::ColourGradient (purple.withAlpha (0.30f), b.getRight(), b.getBottom(), purple.withAlpha (0.f), b.getRight() - 300, b.getBottom() - 200, true)); g.fillAll();
    g.setColour (neon.withAlpha (0.5f)); g.drawRoundedRectangle (b.reduced (6), 12.0f, 1.5f);

    g.setColour (neon);   g.setFont (juce::FontOptions (22.0f, juce::Font::bold)); g.drawText ("DKC LAB", 24, 16, 200, 28, juce::Justification::left);
    g.setColour (purple); g.setFont (juce::FontOptions (13.0f, juce::Font::bold)); g.drawText ("AUTO KEY", 24, 42, 200, 18, juce::Justification::left);

    const int k = proc.analyzer.key.load(), alt = proc.analyzer.alt.load(), stable = proc.analyzer.stable.load();
    const float conf = proc.analyzer.confidence.load(), cents = proc.analyzer.tuningCents.load();
    const float bpm = proc.analyzer.bpm.load() * proc.bpmMul.load();
    juce::String tonic = "--", mode = "LISTENING", cam = "--", notes = "--", rel;
    if (k >= 0)
    {
        tonic = dkc::noteName (k % 12); mode = modeName (k); cam = k < 12 ? camMaj[k] : camMin[k - 12]; notes = notesOf (k);
        const int r = Analyzer::relative (k);
        rel = "= " + juce::String (dkc::noteName (r % 12)) + " " + modeName (r) + " (same notes)";
        if (alt >= 0) rel << "    ALT: " << dkc::noteName (alt % 12) << " " << modeName (alt);
    }
    const juce::String status = proc.analyzer.locked.load() ? "LOCKED" : (stable >= 6 ? "STABLE" : "ANALYZING");

    g.setColour (juce::Colours::white); g.setFont (juce::FontOptions (92.0f, juce::Font::bold)); g.drawText (tonic, 24, 56, 230, 100, juce::Justification::left);
    g.setColour (purple); g.setFont (juce::FontOptions (18.0f, juce::Font::bold)); g.drawText (mode + "   |   CAMELOT " + cam, 28, 158, 330, 22, juce::Justification::left);
    g.setColour (neon);   g.setFont (juce::FontOptions (14.0f, juce::Font::bold)); g.drawText ("NOTES  " + notes, 28, 180, 400, 18, juce::Justification::left);
    g.setColour (juce::Colours::white.withAlpha (0.65f)); g.setFont (juce::FontOptions (12.0f)); g.drawText (rel, 28, 198, 420, 16, juce::Justification::left);

    g.setColour (neon); g.setFont (juce::FontOptions (52.0f, juce::Font::bold)); g.drawText (bpm > 0 ? juce::String (bpm, 1) : "--", 24, 218, 170, 58, juce::Justification::left);
    g.setColour (juce::Colours::white.withAlpha (0.6f)); g.setFont (juce::FontOptions (14.0f, juce::Font::bold)); g.drawText ("BPM", 180, 242, 50, 20, juce::Justification::left);

    juce::Rectangle<float> bar (28, 292, 294, 8);
    g.setColour (juce::Colours::white.withAlpha (0.1f)); g.fillRoundedRectangle (bar, 4);
    g.setGradientFill (juce::ColourGradient (neon, bar.getX(), 0, purple, bar.getRight(), 0, false)); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * conf), 4);
    g.setColour (juce::Colours::white.withAlpha (0.6f)); g.setFont (juce::FontOptions (11.0f));
    g.drawText (status + "   CONF " + juce::String ((int) (conf * 100)) + "%   TUNING " + juce::String (cents, 0) + " cents", 28, 304, 330, 16, juce::Justification::left);

    drawCup (g, { 455.0f, 230.0f, 78.0f, 125.0f });
}
