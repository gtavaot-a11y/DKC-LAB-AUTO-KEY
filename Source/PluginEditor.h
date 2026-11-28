#pragma once
#include "PluginProcessor.h"

class DKCEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DKCEditor (DKCProcessor&);
    ~DKCEditor() override { stopTimer(); }
    void paint (juce::Graphics&) override;
private:
    struct DragPad : juce::Component
    {
        std::function<juce::File()> getFile;
        bool dragging = false;
        void paint (juce::Graphics& g) override;
        void mouseDown (const juce::MouseEvent&) override { dragging = false; }
        void mouseDrag (const juce::MouseEvent& e) override;
    };
    void timerCallback() override { repaint(); }
    void drawCup (juce::Graphics&, juce::Rectangle<float>);
    juce::String keySummary() const;
    juce::File makeScaleMidi() const;

    DKCProcessor& proc;
    juce::TextButton resetBtn { "RESET" }, lockBtn { "LOCK" }, midiBtn { "MIDI OUT" },
                     copyBtn { "COPY KEY" }, halfBtn { "1/2" }, dblBtn { "x2" };
    DragPad dragPad;
};
