#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;
using Range = juce::NormalisableRange<float>;

juce::AudioProcessorValueTreeState::ParameterLayout FlexVoiceAudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;

    // Noise Gate
    l.add(std::make_unique<APF>("gateThresh", "Gate Threshold", Range(-80.0f, -20.0f, 0.1f), -52.0f));
    l.add(std::make_unique<APF>("gateRelease", "Gate Release", Range(20.0f, 500.0f, 1.0f), 120.0f));

    // EQ
    l.add(std::make_unique<APF>("lowCutFreq", "Low Cut Hz", Range(40.0f, 250.0f, 1.0f), 90.0f));
    l.add(std::make_unique<APF>("mudCut", "Mud Cut 250Hz dB", Range(-9.0f, 0.0f, 0.1f), -3.0f));
    l.add(std::make_unique<APF>("body", "Body 180Hz dB", Range(-3.0f, 6.0f, 0.1f), 1.5f));
    l.add(std::make_unique<APF>("harshCut", "Harsh Cut 3.5kHz dB", Range(-8.0f, 0.0f, 0.1f), -2.5f));
    l.add(std::make_unique<APF>("air", "Air 10kHz dB", Range(0.0f, 10.0f, 0.1f), 4.0f));

    // Compressor
    l.add(std::make_unique<APF>("compThresh", "Comp Threshold", Range(-40.0f, 0.0f, 0.1f), -20.0f));
    l.add(std::make_unique<APF>("compRatio", "Comp Ratio", Range(1.0f, 10.0f, 0.1f), 4.0f));
    l.add(std::make_unique<APF>("compAttack", "Comp Attack ms", Range(1.0f, 60.0f, 0.1f), 8.0f));
    l.add(std::make_unique<APF>("compRelease", "Comp Release ms", Range(30.0f, 400.0f, 1.0f), 90.0f));
    l.add(std::make_unique<APF>("compMakeup", "Comp Makeup dB", Range(0.0f, 18.0f, 0.1f), 6.0f));

    // De-esser
    l.add(std::make_unique<APF>("deessFreq", "De-ess Freq Hz", Range(4000.0f, 10000.0f, 10.0f), 7000.0f));
    l.add(std::make_unique<APF>("deessAmount", "De-ess Amount", Range(0.0f, 1.0f, 0.01f), 0.6f));
    l.add(std::make_unique<APF>("deessThresh", "De-ess Threshold", Range(-50.0f, -5.0f, 0.1f), -28.0f));

    // Saturação
    l.add(std::make_unique<APF>("satDrive", "Saturation Drive", Range(0.0f, 1.0f, 0.01f), 0.25f));
    l.add(std::make_unique<APF>("satMix", "Saturation Mix", Range(0.0f, 1.0f, 0.01f), 0.5f));

    // Estéreo
    l.add(std::make_unique<APF>("width", "Stereo Width", Range(0.0f, 2.0f, 0.01f), 1.0f));

    // Delay
    l.add(std::make_unique<APF>("delayTime", "Delay Time ms", Range(40.0f, 800.0f, 1.0f), 280.0f));
    l.add(std::make_unique<APF>("delayFeedback", "Delay Feedback", Range(0.0f, 0.85f, 0.01f), 0.3f));
    l.add(std::make_unique<APF>("delayMix", "Delay Mix", Range(0.0f, 1.0f, 0.01f), 0.12f));

    // Reverb
    l.add(std::make_unique<APF>("reverbSize", "Reverb Size", Range(0.0f, 1.0f, 0.01f), 0.55f));
    l.add(std::make_unique<APF>("reverbDamp", "Reverb Damping", Range(0.0f, 1.0f, 0.01f), 0.6f));
    l.add(std::make_unique<APF>("reverbMix", "Reverb Mix", Range(0.0f, 1.0f, 0.01f), 0.12f));

    // Saída
    l.add(std::make_unique<APF>("outGain", "Output dB", Range(-24.0f, 12.0f, 0.1f), 0.0f));

    return l;
}

FlexVoiceAudioProcessor::FlexVoiceAudioProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
    apvts(*this, nullptr, "PARAMS", createLayout())
{
}

FlexVoiceAudioProcessor::~FlexVoiceAudioProcessor() {}

void FlexVoiceAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    juce::dsp::ProcessSpec spec{ sampleRate, (juce::uint32)samplesPerBlock, 1 };

    for (int c = 0; c < 2; ++c)
    {
        lowCut[c].prepare(spec);   bodyBell[c].prepare(spec);
        mudCut[c].prepare(spec);   harshCut[c].prepare(spec);
        airShelf[c].prepare(spec); deessBand[c].prepare(spec);
        lowCut[c].reset(); bodyBell[c].reset(); mudCut[c].reset();
        harshCut[c].reset(); airShelf[c].reset(); deessBand[c].reset();
    }

    delayBuffer.setSize(2, (int)(sampleRate * 1.0) + 8);
    delayBuffer.clear();
    delayWritePos = 0;

    reverb.reset();
    reverb.setSampleRate(sampleRate);

    gateEnv = 0.0f; gateGain = 1.0f; compEnv = 0.0f; deessEnv = 0.0f;
}

void FlexVoiceAudioProcessor::releaseResources() {}

bool FlexVoiceAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return out == layouts.getMainInputChannelSet();
}

static inline float dbToGain(float db) { return std::pow(10.0f, db / 20.0f); }
static inline float gainToDb(float g) { return 20.0f * std::log10(juce::jmax(g, 1.0e-6f)); }

void FlexVoiceAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh = juce::jmin(buffer.getNumChannels(), 2);
    const int n = buffer.getNumSamples();
    auto P = [this](const char* id) { return apvts.getRawParameterValue(id)->load(); };

    // ---------- Atualiza filtros do EQ ----------
    for (int c = 0; c < numCh; ++c)
    {
        *lowCut[c].coefficients = *Coeffs::makeHighPass(sr, P("lowCutFreq"), 0.707f);
        *mudCut[c].coefficients = *Coeffs::makePeakFilter(sr, 250.0f, 1.0f, dbToGain(P("mudCut")));
        *bodyBell[c].coefficients = *Coeffs::makePeakFilter(sr, 180.0f, 0.9f, dbToGain(P("body")));
        *harshCut[c].coefficients = *Coeffs::makePeakFilter(sr, 3500.0f, 1.2f, dbToGain(P("harshCut")));
        *airShelf[c].coefficients = *Coeffs::makeHighShelf(sr, 10000.0f, 0.7f, dbToGain(P("air")));
        *deessBand[c].coefficients = *Coeffs::makeBandPass(sr, P("deessFreq"), 1.5f);
    }

    // ---------- Coeficientes de tempo ----------
    auto coef = [this](float ms) { return std::exp(-1.0f / (0.001f * ms * (float)sr)); };

    const float gateThresh = P("gateThresh");
    const float gateRelC = coef(P("gateRelease"));
    const float gateAtkC = coef(2.0f);

    const float cThresh = P("compThresh"), cRatio = P("compRatio");
    const float cAtk = coef(P("compAttack")), cRel = coef(P("compRelease"));
    const float cMakeup = dbToGain(P("compMakeup"));

    const float dsAmt = P("deessAmount"), dsThresh = P("deessThresh");
    const float dsAtk = coef(1.0f), dsRel = coef(40.0f);

    const float drive = 1.0f + P("satDrive") * 9.0f;
    const float satMix = P("satMix");
    const float width = P("width");
    const float outG = dbToGain(P("outGain"));

    const int delaySamples = juce::jlimit(1, delayBuffer.getNumSamples() - 1, (int)(P("delayTime") * 0.001f * (float)sr));
    const float dFb = P("delayFeedback"), dMix = P("delayMix");

    juce::Reverb::Parameters rp;
    rp.roomSize = P("reverbSize"); rp.damping = P("reverbDamp");
    rp.wetLevel = 1.0f; rp.dryLevel = 0.0f; rp.width = 1.0f; rp.freezeMode = 0.0f;
    reverb.setParameters(rp);
    const float rMix = P("reverbMix");

    // Se a entrada for mono, duplica para o canal 2 (processa em estéreo)
    float* L = buffer.getWritePointer(0);
    float* R = numCh > 1 ? buffer.getWritePointer(1) : nullptr;

    for (int i = 0; i < n; ++i)
    {
        float s[2] = { L[i], R ? R[i] : L[i] };

        // ---------- 1) NOISE GATE (detector linkado) ----------
        float lvl = juce::jmax(std::abs(s[0]), std::abs(s[1]));
        gateEnv = lvl > gateEnv ? lvl + gateAtkC * (gateEnv - lvl) : lvl + gateRelC * (gateEnv - lvl);
        float targetGain = gainToDb(gateEnv) > gateThresh ? 1.0f : 0.0f;
        gateGain = targetGain > gateGain ? targetGain + gateAtkC * (gateGain - targetGain)
            : targetGain + gateRelC * (gateGain - targetGain);
        s[0] *= gateGain; s[1] *= gateGain;

        // ---------- 2) EQ ----------
        for (int c = 0; c < 2; ++c)
        {
            int k = juce::jmin(c, numCh - 1);
            s[c] = lowCut[k].processSample(s[c]);
            s[c] = mudCut[k].processSample(s[c]);
            s[c] = bodyBell[k].processSample(s[c]);
            s[c] = harshCut[k].processSample(s[c]);
        }

        // ---------- 3) COMPRESSOR (RMS-ish linkado, soft knee simples) ----------
        float cl = juce::jmax(std::abs(s[0]), std::abs(s[1]));
        compEnv = cl > compEnv ? cl + cAtk * (compEnv - cl) : cl + cRel * (compEnv - cl);
        float envDb = gainToDb(compEnv);
        float over = envDb - cThresh;
        float gr = 0.0f;
        if (over > 0.0f) gr = over * (1.0f - 1.0f / cRatio);
        float cg = dbToGain(-gr) * cMakeup;
        s[0] *= cg; s[1] *= cg;

        // ---------- 4) DE-ESSER (reduz só a banda de sibilância) ----------
        {
            float band[2];
            for (int c = 0; c < 2; ++c)
                band[c] = deessBand[juce::jmin(c, numCh - 1)].processSample(s[c]);

            float dl = juce::jmax(std::abs(band[0]), std::abs(band[1]));
            deessEnv = dl > deessEnv ? dl + dsAtk * (deessEnv - dl) : dl + dsRel * (deessEnv - dl);
            float overS = gainToDb(deessEnv) - dsThresh;
            if (overS > 0.0f)
            {
                float redDb = juce::jmin(overS * dsAmt * 1.5f, 12.0f);
                float redG = dbToGain(-redDb) - 1.0f; // ganho a somar na banda
                s[0] += band[0] * redG; s[1] += band[1] * redG;
            }
        }

        // ---------- 5) SATURAÇÃO (tanh, paralela) ----------
        for (int c = 0; c < 2; ++c)
        {
            float dry = s[c];
            float wet = std::tanh(dry * drive) / std::tanh(drive);
            s[c] = dry * (1.0f - satMix) + wet * satMix;
        }

        // ---------- 6) EQ de brilho (Air) depois da saturação ----------
        for (int c = 0; c < 2; ++c)
            s[c] = airShelf[juce::jmin(c, numCh - 1)].processSample(s[c]);

        // ---------- 7) LARGURA ESTÉREO (mid/side) ----------
        {
            float mid = 0.5f * (s[0] + s[1]);
            float side = 0.5f * (s[0] - s[1]) * width;
            s[0] = mid + side; s[1] = mid - side;
        }

        // ---------- 8) DELAY (feedback, estéreo ping-pong leve) ----------
        {
            int rpos = delayWritePos - delaySamples;
            if (rpos < 0) rpos += delayBuffer.getNumSamples();
            float d0 = delayBuffer.getSample(0, rpos);
            float d1 = delayBuffer.getSample(1, rpos);
            delayBuffer.setSample(0, delayWritePos, s[0] + d1 * dFb);
            delayBuffer.setSample(1, delayWritePos, s[1] + d0 * dFb);
            if (++delayWritePos >= delayBuffer.getNumSamples()) delayWritePos = 0;
            s[0] += d0 * dMix; s[1] += d1 * dMix;
        }

        // ---------- 9) REVERB (paralelo) ----------
        {
            float rl = s[0] * rMix, rr = s[1] * rMix;
            reverb.processStereo(&rl, &rr, 1);
            s[0] += rl; s[1] += rr;
        }

        // ---------- 10) GANHO DE SAÍDA + limitador suave ----------
        s[0] = juce::jlimit(-1.0f, 1.0f, std::tanh(s[0] * outG));
        s[1] = juce::jlimit(-1.0f, 1.0f, std::tanh(s[1] * outG));

        L[i] = s[0];
        if (R) R[i] = s[1];
    }
}

juce::AudioProcessorEditor* FlexVoiceAudioProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor(*this);
}

void FlexVoiceAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void FlexVoiceAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

// Cria a instância do plugin
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new FlexVoiceAudioProcessor();
}