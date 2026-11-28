#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Analyzer.h"

class DKCProcessor : public juce::AudioProcessor
{
public:
    DKCProcessor() : AudioProcessor (BusesProperties()
        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)), worker (*this) {}
    ~DKCProcessor() override { worker.stopThread (2000); }

    Analyzer analyzer;
    std::atomic<bool>  midiOut { false };   // send detected scale as held MIDI notes
    std::atomic<float> bpmMul  { 1.f };     // half/double-time correction
    void requestReset() { resetFlag = true; }

    void prepareToPlay (double sr, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    { return l.getMainOutputChannelSet() == l.getMainInputChannelSet()
          && (l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
           || l.getMainOutputChannelSet() == juce::AudioChannelSet::mono()); }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "DKC Lab Auto Key"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

private:
    struct Worker : juce::Thread
    {
        explicit Worker (DKCProcessor& p) : juce::Thread ("DKC analysis"), owner (p) {}
        void run() override;
        DKCProcessor& owner;
    };
    friend struct Worker;
    juce::AbstractFifo fifo { 1 << 19 };
    std::vector<float> fifoBuf = std::vector<float> (1 << 19);
    std::atomic<bool> resetFlag { false };
    uint16_t sentMask = 0;
    Worker worker;
};
