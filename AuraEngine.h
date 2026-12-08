#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

class AuraEngine
{
    static constexpr float pi = 3.14159265359f;

    struct Delay
    {
        std::vector<float> data;
        int head = 0, valid = 0;
        void prepare(int size) { data.assign(size, 0.0f); clear(); }
        void clear() { head = valid = 0; }
        float read(float age) const
        {
            const auto k = static_cast<int>(age);
            const auto n = static_cast<int>(data.size());
            const auto first = k <= valid ? data[(head - k + n) % n] : 0.0f;
            const auto second = k < valid ? data[(head - k - 1 + n) % n] : 0.0f;
            return first + (age - k) * (second - first);
        }
        void push(float x)
        {
            data[head] = x;
            const auto n = static_cast<int>(data.size());
            if (++head == n) head = 0;
            if (valid < n - 1) ++valid;
        }
        float diffuse(float x, float age, float gain)
        {
            const auto old = read(age);
            const auto y = old - gain * x;
            push(x + gain * y);
            return y;
        }
    };

    struct HighPass
    {
        float s1 = 0, s2 = 0;
        float process(float x, float g, float damping)
        {
            const float v1 = (s1 + g * (x - s2)) / (1.0f + g * (g + damping));
            const float v2 = s2 + g * v1;
            s1 = 2 * v1 - s1;
            s2 = 2 * v2 - s2;
            return x - damping * v1 - v2;
        }
    };

    struct Channel
    {
        Delay history, first, second;
        HighPass directFilter, wetFilter;
        float slow = 0, shimmerLow = 0, shimmerHigh = 0;
        void clear()
        {
            history.clear();
            first.clear();
            second.clear();
            directFilter = wetFilter = {};
            slow = shimmerLow = shimmerHigh = 0;
        }
    };

public:
    void prepare(double sampleRate, float initial)
    {
        rate = static_cast<float>(sampleRate);
        attack = 1 - std::exp(-1.0f / (0.004f * rate));
        shimmerLP = pole(4900.0f);
        shimmerHP = pole(330.0f);
        slowPole = pole(580.0f);
        sidePole = pole(180.0f);
        for (auto& c : channels)
        {
            c.history.prepare(static_cast<int>(rate * 0.20f) + 4);
            c.first.prepare(static_cast<int>(rate * 0.025f) + 4);
            c.second.prepare(static_cast<int>(rate * 0.035f) + 4);
        }
        for (size_t i = 0; i < lines.size(); ++i)
            lines[i].prepare(static_cast<int>(rate * (times[i] + 0.003f)) + 4);
        clear();
        amount = initial;
    }

    std::array<float, 2> process(float left, float right, float target, bool stereo)
    {
        // The final clean crossfade reaches exact unity in at most 20 ms.
        const auto fall = 1.0f / (0.020f * rate);
        amount += target == 0 ? -std::min(amount, fall) : (target - amount) * attack;
        if (amount == 0)
        {
            if (active) clear();
            return { left, right };
        }

        active = true;
        const auto a = amount;
        const auto a2 = a * a;
        const auto cleanBlend = std::min(1.0f, a * 12.0f);
        if (++coefficientClock >= 16)
        {
            coefficientClock = 0;
            cutoff = std::tan(pi * (20.0f + 1480.0f * std::pow(a, 2.8f)) / rate);
            damping = 1.4142f - 0.48f * a2;
            const auto decay = 0.5f + 24.5f * a2 * a;
            const auto feedbackExponent = -6.907755f / decay;
            for (size_t i = 0; i < gains.size(); ++i)
                gains[i] = std::exp(feedbackExponent * times[i] * (0.72f + 0.28f * a));
            dampingPole = pole(6200.0f - 2100.0f * a);
        }

        const std::array<float, 2> dry { left, right };
        std::array<float, 2> direct {}, send {};
        for (size_t i = 0; i < channels.size(); ++i)
        {
            auto& c = channels[i];
            const auto x = c.directFilter.process(std::clamp(dry[i], -32.0f, 32.0f), cutoff, damping);
            c.slow += slowPole * (x - c.slow);
            const auto softened = x + 0.78f * a2 * (c.slow - x);
            direct[i] = x + 0.48f * a2 * (softened - x);

            // Three overlapping Hann-window grains with slowly moving read heads.
            float blur = 0;
            for (int grain = 0; grain < 3; ++grain)
            {
                const auto p = wrap(grainPhase + grain / 3.0f + 0.16f * static_cast<float>(i));
                const auto window = 0.5f - 0.5f * std::cos(2 * pi * p);
                const auto delay = 0.007f + (0.020f + 0.110f * a) * p;
                blur += window * c.history.read(rate * delay);
            }
            const auto p = wrap(octavePhase + 0.23f * static_cast<float>(i));
            const auto q = wrap(p + 0.5f);
            const auto window = 0.5f - 0.5f * std::cos(2 * pi * p);
            const auto octave = window * c.history.read(rate * (0.005f + 0.055f * (1 - p)))
                + (1 - window) * c.history.read(rate * (0.005f + 0.055f * (1 - q)));
            c.history.push(softened);
            c.shimmerLow += shimmerHP * (octave - c.shimmerLow);
            c.shimmerHigh += shimmerLP * (octave - c.shimmerLow - c.shimmerHigh);
            const auto grainMix = 0.18f * a + 0.78f * a2;
            const auto feed = softened + grainMix * (blur / 1.5f - softened)
                + (0.025f * a + 0.31f * a2) * c.shimmerHigh;
            const auto d = c.first.diffuse(feed, rate * (0.0081f + 0.0033f * i), 0.55f);
            send[i] = c.second.diffuse(d, rate * (0.0167f + 0.0052f * i), 0.53f);
        }

        grainPhase = wrap(grainPhase + 0.61f / rate);
        octavePhase = wrap(octavePhase + 1.0f / (0.055f * rate));

        std::array<float, 8> taps {};
        float sum = 0;
        for (size_t i = 0; i < lines.size(); ++i)
        {
            if (coefficientClock == 0)
            {
                phases[i] = wrap(phases[i] + (0.10f + 0.037f * i) * 16.0f / rate);
                const auto nextDelay = rate * (times[i] * (0.72f + 0.28f * a)
                    + (0.00024f + 0.0018f * a2) * std::sin(2 * pi * phases[i]));
                if (delaySamples[i] == 0) delaySamples[i] = nextDelay;
                delayStep[i] = (nextDelay - delaySamples[i]) / 16.0f;
            }
            delaySamples[i] += delayStep[i];
            const auto read = lines[i].read(delaySamples[i]);
            low[i] += dampingPole * (read - low[i]);
            taps[i] = read + (0.16f + 0.08f * a) * (low[i] - read);
            sum += taps[i];
        }

        // Orthogonal Householder feedback with independent RT60 gains.
        const float mid = (send[0] + send[1]) * 0.5f;
        const float side = (send[0] - send[1]) * 0.5f;
        float wetMid = 0;
        float wetSide = 0;
        for (size_t i = 0; i < lines.size(); ++i)
        {
            const auto m = (i & 1) ? -1.0f : 1.0f;
            const auto s = (i & 2) ? -1.0f : 1.0f;
            lines[i].push(0.31f * (m * mid + s * side) + gains[i] * (taps[i] - 0.25f * sum));
            wetMid += m * taps[i];
            wetSide += ((i & 4) ? -s : s) * taps[i];
        }

        const auto wetScale = 0.52f / (1.0f + 1.25f * a2);
        wetMid = (0.29f * mid + 0.36f * wetMid) * wetScale;
        wetSide = (0.30f * side + 0.36f * wetSide) * wetScale;
        sideLow += sidePole * (wetSide - sideLow);
        wetSide = stereo ? (wetSide - sideLow) * (0.48f + 0.89f * a) : 0.0f;

        std::array<float, 2> output {};
        const auto wetMix = 0.42f * a + 0.55f * std::sqrt(a);
        for (size_t i = 0; i < channels.size(); ++i)
        {
            const auto wet = channels[i].wetFilter.process(wetMid + (i == 0 ? wetSide : -wetSide),
                                                          cutoff, damping);
            const auto effected = (1.0f - 0.965f * a2) * direct[i] + (2.2f + 2.5f * a2) * wetMix * wet;
            const auto magnitude = std::abs(effected);
            const auto protectedSample = magnitude <= 0.88f ? effected
                : std::copysign(0.88f + 0.12f * (1.0f - std::exp(-(magnitude - 0.88f) / 0.12f)), effected);
            output[i] = (1.0f - cleanBlend) * dry[i] + cleanBlend * protectedSample;
        }
        return output;
    }

    void reset(float initial)
    {
        clear();
        amount = initial;
    }

private:
    float pole(float hz) const { return 1.0f - std::exp(-2.0f * pi * hz / rate); }
    static float wrap(float p) { return p - std::floor(p); }

    void clear()
    {
        for (auto& c : channels) c.clear();
        for (auto& line : lines) line.clear();
        low.fill(0);
        delaySamples.fill(0);
        for (size_t i = 0; i < phases.size(); ++i) phases[i] = static_cast<float>(i) / 8.0f;
        grainPhase = octavePhase = sideLow = 0;
        coefficientClock = 15;
        active = false;
    }

    static constexpr std::array<float, 8> times {
        0.0371f, 0.0437f, 0.0533f, 0.0611f, 0.0719f, 0.0839f, 0.0973f, 0.1097f
    };
    std::array<Channel, 2> channels;
    std::array<Delay, 8> lines;
    std::array<float, 8> phases {}, gains {}, low {}, delaySamples {}, delayStep {};
    float rate = 48000, amount = 0, attack = 0, cutoff = 0, damping = 0;
    float dampingPole = 0, slowPole = 0, sidePole = 0;
    float shimmerHP = 0, shimmerLP = 0, grainPhase = 0, octavePhase = 0, sideLow = 0;
    int coefficientClock = 15;
    bool active = false;
};


