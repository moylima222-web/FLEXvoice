#pragma once
#include <JuceHeader.h>

class FlexVoiceAudioProcessor : public juce::AudioProcessor
{
public:
    FlexVoiceAudioProcessor();
    ~FlexVoiceAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    using Filter = juce::dsp::IIR::Filter<float>;
    using Coeffs = juce::dsp::IIR::Coefficients<float>;

    // Filtros do EQ (um por canal)
    Filter lowCut[2], bodyBell[2], mudCut[2], harshCut[2], airShelf[2];
    // Filtros do de-esser (detector em banda de sibilância)
    Filter deessBand[2];

    // Dinâmica
    float gateEnv = 0.0f, gateGain = 1.0f;
    float compEnv = 0.0f;
    float deessEnv = 0.0f;

    // Delay
    juce::AudioBuffer<float> delayBuffer;
    int delayWritePos = 0;
    float delayFeedbackState[2]{ 0.0f, 0.0f };

    // Reverb
    juce::Reverb reverb;

    double sr = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(FlexVoiceAudioProcessor)
};