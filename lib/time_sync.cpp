#include <iostream>
#include <vector>
#include <complex>
#include <cmath>

std::vector<int> ted(std::vector<std::complex<double>> &matched, int samples_per_symbol)
{
    if (matched.size() < static_cast<size_t>(2 * samples_per_symbol) || samples_per_symbol <= 0)
    {
        return {0};
    }

    const double bn_ts = 0.01;
    const double detector_gain = 0.02;
    const double zeta = std::sqrt(2.0) / 2.0;
    const double theta = (bn_ts / samples_per_symbol) / (zeta + (0.25 / zeta));
    const double k1 = -4.0 * zeta * theta / ((1.0 + 2.0 * zeta * theta + std::pow(theta, 2.0)) * detector_gain);
    const double k2 = -4.0 * std::pow(theta, 2.0) / ((1.0 + 2.0 * zeta * theta + std::pow(theta, 2.0)) * detector_gain);

    double p2 = 0.0;
    int offset = 0;
    std::vector<int> indices;
    indices.push_back(0);

    for (int base_index = 0; base_index + samples_per_symbol < static_cast<int>(matched.size()); base_index += samples_per_symbol)
    {
        const int current_index = base_index + offset;
        const int middle_index = current_index + samples_per_symbol / 2;
        const int next_index = current_index + samples_per_symbol;

        if (current_index < 0 || middle_index < 0 || next_index < 0 || next_index >= static_cast<int>(matched.size()))
        {
            break;
        }

        const double error = (matched[next_index].real() - matched[current_index].real()) * matched[middle_index].real()
                           + (matched[next_index].imag() - matched[current_index].imag()) * matched[middle_index].imag();
        const double p1 = error * k1;
        p2 = p2 + p1 + error * k2;

        while (p2 > 1.0)
        {
            p2 -= 1.0;
        }
        while (p2 < -1.0)
        {
            p2 += 1.0;
        }

        offset = static_cast<int>(std::lround(p2 * samples_per_symbol));
        indices.push_back(next_index);
    }

    return indices;
}

std::vector<std::complex<double>> symbol_sync(std::vector<std::complex<double>> &matched, int nsps)
{
    std::vector<int> ted_idxs = ted(matched, nsps);

    std::vector<std::complex<double>> symb_samples;
    symb_samples.resize(ted_idxs.size());
    for (size_t index = 0; index < ted_idxs.size(); ++index)
    {
        symb_samples[index] = matched[static_cast<size_t>(ted_idxs[index])];
    }
    return symb_samples;
}

std::vector<std::complex<double>> clock_recovery_mueller_muller(const std::vector<std::complex<double>>& samples, double sps) {
    if (samples.empty() || sps <= 0.0)
    {
        return {};
    }

    double mu = 0.0;
    std::vector<std::complex<double>> out(samples.size() + 10);
    std::vector<std::complex<double>> out_rail(samples.size() + 10);
    size_t i_in = 0;
    size_t i_out = 2;

    while (i_out < samples.size() && i_in + static_cast<size_t>(std::ceil(sps)) < samples.size()) {
        out[i_out] = samples[i_in];

        out_rail[i_out] = std::complex<double>(
            std::real(out[i_out]) >= 0.0 ? 1.0 : -1.0,
            std::imag(out[i_out]) >= 0.0 ? 1.0 : -1.0
        );

        const std::complex<double> x = (out_rail[i_out] - out_rail[i_out - 2]) * std::conj(out[i_out - 1]);
        const std::complex<double> y = (out[i_out] - out[i_out - 2]) * std::conj(out_rail[i_out - 1]);
        const double mm_error = std::real(y - x);

        mu += sps + 0.01 * mm_error;
        i_in += static_cast<size_t>(std::floor(mu));
        mu = mu - std::floor(mu);
        ++i_out;
    }
    return std::vector<std::complex<double>>(out.begin() + 2, out.begin() + i_out);
}
