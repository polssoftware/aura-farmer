#include <juce_audio_processors/juce_audio_processors.h>
#include "AuraEngine.h"

namespace
{
constexpr auto auraId = "aura";
constexpr auto bypassId = "bypass";
constexpr float pi = juce::MathConstants<float>::pi;

class Processor final : public juce::AudioProcessor
{
public:
    Processor()
        : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                          .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
          parameters(*this, nullptr, "AuraFarmer", layout()),
          aura(parameters.getRawParameterValue(auraId)), bypass(parameters.getRawParameterValue(bypassId))
    {
    }

    static juce::AudioProcessorValueTreeState::ParameterLayout layout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout result;
        result.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { auraId, 1 }, "Aura", juce::NormalisableRange<float>(0.0f, 100.0f, 0.01f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel("%")));
        result.add(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID { bypassId, 1 }, "Bypass", false));
        return result;
    }

    const juce::String getName() const override { return "Aura Farmer"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 25.2; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    juce::AudioProcessorParameter* getBypassParameter() const override
    {
        return parameters.getParameter(bypassId);
    }
    bool isBusesLayoutSupported(const BusesLayout& buses) const override
    {
        const auto output = buses.getMainOutputChannelSet();
        return output == buses.getMainInputChannelSet()
            && (output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo());
    }

    void prepareToPlay(double sampleRate, int) override
    {
        engine.prepare(sampleRate, bypass->load() > 0.5f ? 0.0f : aura->load() * 0.01f);
        setLatencySamples(0);
    }
    void releaseResources() override {}
    void reset() override { engine.reset(0); }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        render(buffer, bypass->load() > 0.5f);
    }
    void processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        render(buffer, true);
    }

    void render(juce::AudioBuffer<float>& buffer, bool isBypassed)
    {
        juce::ScopedNoDenormals noDenormals;
        if (buffer.getNumChannels() == 0) return;
        const auto stereo = buffer.getNumChannels() > 1;
        auto* left = buffer.getWritePointer(0);
        auto* right = stereo ? buffer.getWritePointer(1) : nullptr;
        const auto target = isBypassed ? 0.0f : aura->load() * 0.01f;
        float peak = 0;
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
        {
            const auto l = std::isfinite(left[sample]) ? left[sample] : 0.0f;
            const auto rawRight = stereo ? right[sample] : l;
            const auto r = std::isfinite(rawRight) ? rawRight : 0.0f;
            peak = std::max({ peak, std::abs(l), std::abs(r) });
            const auto output = engine.process(l, r, target, stereo);
            left[sample] = output[0];
            if (stereo) right[sample] = output[1];
        }
        inputPeak.store(peak, std::memory_order_relaxed);
    }

    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    void getStateInformation(juce::MemoryBlock& output) override
    {
        if (const auto xml = parameters.copyState().createXml()) copyXmlToBinary(*xml, output);
    }
    void setStateInformation(const void* bytes, int size) override
    {
        if (const auto xml = getXmlFromBinary(bytes, size))
            if (xml->hasTagName(parameters.state.getType()))
                parameters.replaceState(juce::ValueTree::fromXml(*xml));
    }

    juce::AudioProcessorValueTreeState parameters;
    std::atomic<float> inputPeak { 0 };

private:
    std::atomic<float>* aura;
    std::atomic<float>* bypass;
    AuraEngine engine;
};

class KnobLook final : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float value, float start, float end, juce::Slider&) override
    {
        const auto radius = 0.46f * static_cast<float>(std::min(width, height));
        const juce::Point<float> c { x + width * 0.5f, y + height * 0.5f };
        const auto ring = juce::Rectangle<float>(radius * 2, radius * 2).withCentre(c);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff284a80), c.x, ring.getY(),
                                             juce::Colour(0xff172c58), c.x, ring.getBottom(), false));
        g.fillEllipse(ring);
        g.setColour(juce::Colour(0xff9fd4f4));
        g.drawEllipse(ring, 1.0f);

        const auto track = radius * 0.83f;
        juce::Path arc;
        arc.addCentredArc(c.x, c.y, track, track, 0, start, end, true);
        g.setColour(juce::Colour(0xff5476aa));
        const juce::PathStrokeType stroke(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.strokePath(arc, stroke);
        if (value > 0)
        {
            juce::Path filled;
            filled.addCentredArc(c.x, c.y, track, track, 0, start, start + value * (end - start), true);
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xff6faaff), ring.getX(), c.y,
                                                 juce::Colour(0xffe9f7ff), ring.getRight(), c.y, false));
            g.strokePath(filled, stroke);
        }
        const auto angle = start + value * (end - start);
        const auto marker = c + juce::Point<float>(std::sin(angle), -std::cos(angle)) * track;
        g.setColour(juce::Colour(0xffefeaff));
        g.fillEllipse(juce::Rectangle<float>(6, 6).withCentre(marker));
        g.setFont(juce::FontOptions(radius * 0.43f, juce::Font::bold));
        const int percent = value == 0 ? 0 : value >= 1 ? 100 : juce::jlimit(1, 99, juce::roundToInt(value * 100));
        g.drawText(juce::String(percent) + "%",
                   ring.withHeight(radius * 0.65f).withCentre(c), juce::Justification::centred);
    }
};

class PowerButton final : public juce::Button
{
public:
    PowerButton() : Button("Bypass") { setClickingTogglesState(true); }

    void paintButton(juce::Graphics& g, bool hover, bool down) override
    {
        const auto area = getLocalBounds().toFloat().reduced(2);
        const auto c = area.getCentre();
        g.setColour(juce::Colour(hover || down ? 0xff395a91 : 0xff315184));
        g.fillEllipse(area);
        g.setColour(getToggleState() ? juce::Colour(0xffff657d) : juce::Colour(0xffecf8ff));
        juce::Path icon;
        icon.addCentredArc(c.x, c.y + 1, 7, 7, 0, 0.64f, 2 * pi - 0.64f, true);
        icon.startNewSubPath(c.x, c.y - 9);
        icon.lineTo(c.x, c.y - 1);
        g.strokePath(icon, juce::PathStrokeType(1.7f, juce::PathStrokeType::curved,
                                                juce::PathStrokeType::rounded));
    }
};

class Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor(Processor& p)
        : AudioProcessorEditor(p), processor(p)
    {
        knob.setLookAndFeel(&knobLook);
        knob.setName("Aura");
        knob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setRotaryParameters(1.23f * pi, 2.77f * pi, true);
        knob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        knob.setDoubleClickReturnValue(true, 0);
        addAndMakeVisible(knob);
        addAndMakeVisible(power);
        auraAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            p.parameters, auraId, knob);
        bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            p.parameters, bypassId, power);
        knob.onValueChange = [this] { repaint(); };
        power.onStateChange = [this] { repaint(); };
        setResizable(true, true);
        setResizeLimits(300, 300, 880, 760);
        setSize(420, 408);
        startTimerHz(30);
    }

    ~Editor() override
    {
        stopTimer();
        knob.setLookAndFeel(nullptr);
    }

    void resized() override
    {
        const int diameter = juce::roundToInt(0.46f * std::min(getWidth(), getHeight()));
        knob.setBounds(juce::Rectangle<int>(diameter, diameter).withCentre({ getWidth() / 2, getHeight() / 2 }));
        power.setBounds(getWidth() - 53, 15, 36, 36);
    }

    void paint(juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        const auto center = knob.getBounds().toFloat().getCentre();
        const auto radius = knob.getWidth() * 0.46f;
        const auto a = static_cast<float>(knob.getValue() * 0.01);
        const bool bypassed = power.getToggleState();
        juce::ColourGradient background(juce::Colour(0xff65bce6), center.x, 0.0f,
                                        juce::Colour(0xff6963d5), center.x, bounds.getBottom(), false);
        background.addColour(0.46, juce::Colour(0xff609fe4));
        g.setGradientFill(background);
        g.fillRect(bounds);
        if (a > 0 && !bypassed)
            paintAura(g, center, radius, a);
        g.setColour(juce::Colour(0xfff7fcff));
        g.setFont(juce::FontOptions(21.0f, juce::Font::bold));
        g.drawText("Aura Farmer", juce::Rectangle<float>(19, 15, bounds.getWidth() - 84, 36),
                   juce::Justification::centredLeft);

        g.setColour(juce::Colours::white.withAlpha(0.28f));
        g.drawRoundedRectangle(bounds.reduced(0.7f), 10, 1);
    }

    void paintOverChildren(juce::Graphics& g) override
    {
        if (power.getToggleState())
        {
            g.excludeClipRegion(power.getBounds());
            g.fillAll(juce::Colour(0x7606040c));
        }
    }

private:
    void timerCallback() override
    {
        if (power.getToggleState() || knob.getValue() == 0) return;
        phase += 0.032f;
        if (phase >= 2 * pi) phase -= 2 * pi;
        const auto level = std::min(1.0f, processor.inputPeak.load(std::memory_order_relaxed));
        audioLevel += 0.18f * (level - audioLevel);
        repaint();
    }

    void paintAura(juce::Graphics& g, juce::Point<float> c, float radius, float a) const
    {
        const auto blue = juce::Colour(0xff548dff);
        const auto purple = juce::Colour(0xffb357ff);
        const auto glowSize = radius * (1.20f + 0.61f * a + 0.05f * audioLevel);
        g.setGradientFill(juce::ColourGradient(purple.withAlpha(0.36f * a), c.x, c.y,
                                             blue.withAlpha(0.0f), c.x + glowSize, c.y, true));
        g.fillEllipse(juce::Rectangle<float>(glowSize * 2, glowSize * 2).withCentre(c));
        for (int band = 0; band < 5; ++band)
        {
            juce::Path path;
            for (int point = 0; point < 96; ++point)
            {
                const auto theta = 2 * pi * point / 96.0f;
                const auto wave = std::sin(theta * (3 + band % 2) + phase * (1 + band % 3) + band);
                const auto ripple = std::sin(theta * 7 - phase * 2 + band);
                const auto r = radius * (1.01f + band * 0.10f * a
                                         + a * (0.072f * wave + 0.025f * ripple + 0.04f * audioLevel));
                const auto p = c + juce::Point<float>(std::cos(theta), std::sin(theta)) * r;
                if (point == 0) path.startNewSubPath(p);
                else path.lineTo(p);
            }
            path.closeSubPath();
            const auto tint = blue.interpolatedWith(purple, band * 0.20f)
                                  .interpolatedWith(juce::Colours::white, 0.30f * a * a);
            g.setColour(tint.withAlpha(a * (0.24f + 0.35f * a) / (1.0f + band * 0.28f)));
            g.strokePath(path, juce::PathStrokeType(0.8f + a * 1.15f));
        }
        for (int i = 0; i < static_cast<int>(a * a * 38); ++i)
        {
            const auto angle = i * 2.39996f + phase;
            const auto pulse = 0.5f + 0.5f * std::sin(i * 1.31f - 2 * phase);
            const auto distance = radius * (1.04f + 0.55f * a * pulse);
            const auto p = c + juce::Point<float>(std::cos(angle), std::sin(angle)) * distance;
            const auto size = 1.0f + 2.1f * a * pulse;
            g.setColour(blue.interpolatedWith(juce::Colours::white, pulse).withAlpha(a * pulse * 0.78f));
            g.fillEllipse(juce::Rectangle<float>(size, size).withCentre(p));
        }
    }

    Processor& processor;
    KnobLook knobLook;
    juce::Slider knob;
    PowerButton power;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> auraAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;
    float phase = 0, audioLevel = 0;
};

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }


