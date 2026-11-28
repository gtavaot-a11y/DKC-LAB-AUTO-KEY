#include "PluginProcessor.h"
#include "PluginEditor.h"

void DKCProcessor::Worker::run()
{
    while (! threadShouldExit())
    {
        if (owner.resetFlag.exchange (false)) owner.analyzer.reset();
        const int ready = owner.fifo.getNumReady();
        if (ready > 0)
        {
            int s1, n1, s2, n2;
            owner.fifo.prepareToRead (ready, s1, n1, s2, n2);
            if (n1 > 0) owner.analyzer.process (owner.fifoBuf.data() + s1, n1);
            if (n2 > 0) owner.analyzer.process (owner.fifoBuf.data() + s2, n2);
            owner.fifo.finishedRead (n1 + n2);
        }
        else wait (20);
    }
}

void DKCProcessor::prepareToPlay (double sr, int)
{
    worker.stopThread (2000);
    analyzer.prepare (sr);
    fifo.reset();
    sentMask = 0;
    worker.startThread();
}

void DKCProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int n = buf.getNumSamples(), nch = buf.getNumChannels();
    float mono[512];
    for (int start = 0; start < n; start += 512)            // audio passes through untouched
    {
        const int len = std::min (512, n - start);
        for (int i = 0; i < len; ++i)
        {
            float s = 0;
            for (int c = 0; c < nch; ++c) s += buf.getReadPointer (c)[start + i];
            mono[i] = s / (float) std::max (1, nch);
        }
        int s1, n1, s2, n2;
        fifo.prepareToWrite (len, s1, n1, s2, n2);           // analysis happens on a background thread
        if (n1 > 0) std::copy (mono, mono + n1, fifoBuf.begin() + s1);
        if (n2 > 0) std::copy (mono + n1, mono + n1 + n2, fifoBuf.begin() + s2);
        fifo.finishedWrite (n1 + n2);
    }

    // MIDI scale out: held notes in octaves 3-5 (C3=48). Re-sent whenever the key changes.
    midi.clear();
    const uint16_t want = midiOut.load() ? dkc::scaleMask (analyzer.key.load()) : (uint16_t) 0;
    if (want != sentMask)
    {
        for (int pc = 0; pc < 12; ++pc)
            for (int o = 4; o <= 6; ++o)
                if ((sentMask >> pc) & 1) midi.addEvent (juce::MidiMessage::noteOff (1, o * 12 + pc, (juce::uint8) 0), 0);
        for (int pc = 0; pc < 12; ++pc)
            for (int o = 4; o <= 6; ++o)
                if ((want >> pc) & 1) midi.addEvent (juce::MidiMessage::noteOn (1, o * 12 + pc, (juce::uint8) 100), 0);
        sentMask = want;
    }
}

juce::AudioProcessorEditor* DKCProcessor::createEditor() { return new DKCEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DKCProcessor(); }
