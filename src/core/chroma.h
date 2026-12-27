// What a set's colour filters do to the demodulated colour, worked out once as a list of weights
// for the decoder shader.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "core/signal.h"

namespace crt
{

    // Colour at sample x is the sum of weight[i] times the demodulated signal at x + first + i.
    struct ChromaTaps
    {
        static constexpr int kMost = 64;
        int first = 0, count = 0;
        std::array<float, kMost> weight{};
    };

    inline ChromaTaps chromaTaps(const ColourCircuit& circuit, double sampleHz)
    {
        constexpr double kTau = 6.283185307179586;
        constexpr int kSteps  = 32; // of the circuit for each sample
        const double band     = kTau * circuit.bandpassHz / sampleHz, low = kTau * circuit.lowpassHz / sampleHz;
        const double step     = 1.0 / kSteps;

        // The circuits' answer to one short pulse, a sample at a time. Seen from the subcarrier a
        // tuned band-pass is a single low-pass, so it is one stage here and the low-pass two more.
        std::vector<double> answer;
        double tuned = band, output = 0, slope = 0, total = 0;
        for (int sample = 0; sample < ChromaTaps::kMost - 2; ++sample)
        {
            answer.push_back(output);
            total += output;
            for (int i = 0; i < kSteps; ++i)
            {
                slope += step * (low * low * (tuned - output) - low / circuit.lowpassQ * slope);
                output += step * slope;
                tuned -= step * band * tuned;
            }
        }

        // Drop the far end once next to nothing is left of it.
        double left = 0;
        while (answer.size() > 2 && left + std::abs(answer.back()) < 0.005 * total)
        {
            left += std::abs(answer.back());
            answer.pop_back();
        }

        double sum = 0, moment = 0;
        for (size_t i = 0; i < answer.size(); ++i)
        {
            sum += answer[i];
            moment += double(i) * answer[i];
        }

        // The brightness delay line makes up all of the filters' delay but `lateSeconds`.
        const double made = moment / sum - circuit.lateSeconds * sampleHz;
        const int length = int(answer.size());
        ChromaTaps taps;
        taps.first = int(std::floor(made)) - length + 1;
        taps.count = std::min(length + 1, ChromaTaps::kMost);
        double weights = 0;

        for (int i = 0; i < taps.count; ++i)
        {
            const double at = made - (taps.first + i); // how long after the pulse, in samples
            const int before = int(std::floor(at));
            const double between = at - before;
            auto heard = [&](int k) { return k >= 0 && k < length ? answer[k] : 0.0; };
            const double value = heard(before) * (1 - between) + heard(before + 1) * between;
            taps.weight[i] = float(value);
            weights += value;
        }

        for (int i = 0; i < taps.count; ++i)
        {
            taps.weight[i] = float(taps.weight[i] / weights);
        }

        return taps;
    }

} // namespace crt
