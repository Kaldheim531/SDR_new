#include <algorithm>
#include <cmath>
#include <complex>
#include <fftw3.h>
#include <numbers>
#include <vector>

#include "math_operations.h"

std::vector<std::complex<double>> coarse_freq_sync(std::vector<std::complex<double>> &samples, double coarse_freq, int buffer_size, int sample_rate)
{
    const size_t sample_count = std::min(samples.size(), static_cast<size_t>(std::max(buffer_size, 0)));
    std::vector<std::complex<double>> corrected(sample_count);
    if (sample_rate <= 0)
    {
        return corrected;
    }

    const double phase_step = -2.0 * M_PI * coarse_freq / static_cast<double>(sample_rate);
    for (size_t index = 0; index < sample_count; ++index)
    {
        corrected[index] = samples[index] * std::exp(std::complex<double>(0.0, phase_step * static_cast<double>(index)));
    }

    return corrected;
}

double coarse_max_freq_calculation(std::vector<std::complex<double>> &samples, int buffer_size, int sample_rate)
{
    const size_t sample_count = std::min(samples.size(), static_cast<size_t>(std::max(buffer_size, 0)));
    if (sample_count == 0 || sample_rate <= 0)
    {
        return 0.0;
    }

    std::vector<std::complex<double>> squared_samples(sample_count);
    std::vector<std::complex<double>> fft_out_samples(sample_count);
    std::vector<double> fft_out_abs(sample_count);

    for (size_t index = 0; index < sample_count; ++index)
    {
        squared_samples[index] = std::pow(samples[index], 2.0);
    }

    fftw_plan plan = fftw_plan_dft_1d(static_cast<int>(sample_count),
                                      reinterpret_cast<fftw_complex *>(squared_samples.data()),
                                      reinterpret_cast<fftw_complex *>(fft_out_samples.data()),
                                      FFTW_FORWARD,
                                      FFTW_ESTIMATE);
    fftw_execute(plan);
    fftw_destroy_plan(plan);

    for (size_t index = 0; index < sample_count; ++index)
    {
        fft_out_abs[index] = std::abs(fft_out_samples[index]);
    }

    std::rotate(fft_out_abs.begin(), fft_out_abs.begin() + fft_out_abs.size() / 2, fft_out_abs.end());

    const size_t peak_index = static_cast<size_t>(std::distance(fft_out_abs.begin(),
                                                                std::max_element(fft_out_abs.begin(), fft_out_abs.end())));
    const double frequency_step = static_cast<double>(sample_rate) / static_cast<double>(sample_count);
    const double frequency_hz = (static_cast<double>(peak_index) - static_cast<double>(sample_count) / 2.0) * frequency_step;

    return frequency_hz / 2.0;
}

std::vector<std::complex<double>> apply_frequency_offset(const std::vector<std::complex<double>> &samples, double frequency_hz, double sample_rate)
{
    if (samples.empty() || sample_rate <= 0.0)
    {
        return {};
    }

    std::vector<std::complex<double>> shifted(samples.size());
    const double phase_step = 2.0 * M_PI * frequency_hz / sample_rate;

    for (size_t index = 0; index < samples.size(); ++index)
    {
        shifted[index] = samples[index] * std::exp(std::complex<double>(0.0, phase_step * static_cast<double>(index)));
    }

    return shifted;
}

double estimate_normalized_cfo_from_repeated_preamble(const std::vector<std::complex<double>> &samples, int preamble_length, int channel_length)
{
    if (preamble_length <= 0 || channel_length < 0 || samples.size() < static_cast<size_t>(2 * preamble_length + channel_length))
    {
        return 0.0;
    }

    std::complex<double> correlation(0.0, 0.0);
    for (int index = channel_length; index < preamble_length; ++index)
    {
        correlation += samples[static_cast<size_t>(index + preamble_length)] * std::conj(samples[static_cast<size_t>(index)]);
    }

    if (std::abs(correlation) == 0.0)
    {
        return 0.0;
    }

    return std::arg(correlation) / (2.0 * M_PI * static_cast<double>(preamble_length));
}

std::vector<std::complex<double>> correct_frequency_offset(const std::vector<std::complex<double>> &samples, double normalized_frequency_offset)
{
    if (samples.empty())
    {
        return {};
    }

    std::vector<std::complex<double>> corrected(samples.size());
    for (size_t index = 0; index < samples.size(); ++index)
    {
        corrected[index] = std::exp(std::complex<double>(0.0, -2.0 * M_PI * normalized_frequency_offset * static_cast<double>(index))) * samples[index];
    }

    return corrected;
}

std::vector<std::complex<double>> costas_loop_bpsk(const std::vector<std::complex<double>> &samples)
{
    double phase = 0.0;
    double frequency = 0.0;
    const double alpha = 8.0;
    const double beta = 0.02;
    std::vector<std::complex<double>> corrected(samples.size());

    for (size_t index = 0; index < samples.size(); ++index)
    {
        corrected[index] = samples[index] * std::exp(std::complex<double>(0.0, -phase));
        const double error = corrected[index].real() * corrected[index].imag();
        frequency += beta * error;
        phase += frequency + alpha * error;

        while (phase >= 2.0 * M_PI)
        {
            phase -= 2.0 * M_PI;
        }
        while (phase < 0.0)
        {
            phase += 2.0 * M_PI;
        }
    }

    return corrected;
}

std::vector<std::complex<double>> costas_loop(std::vector<std::complex<double>> &in)
{
    if (in.empty())
    {
        return {};
    }

    std::vector<std::complex<double>> iq_corr(in.size());
    const double pi_val = std::numbers::pi;
    const double bn_ts = 0.00001;
    const int samples_per_symbol = 1;
    const double detector_gain = 0.00065;
    const double zeta = std::sqrt(2.0) / 2.0;
    const double theta = (bn_ts / samples_per_symbol) / (zeta + (0.25 / zeta));
    const double k1 = -4.0 * zeta * theta / ((1.0 + 2.0 * zeta * theta + std::pow(theta, 2.0)) * detector_gain);
    const double k2 = -4.0 * std::pow(theta, 2.0) / ((1.0 + 2.0 * zeta * theta + std::pow(theta, 2.0)) * detector_gain);

    double phase = 0.0;
    double frequency = 0.0;

    for (size_t index = 0; index < in.size(); ++index)
    {
        iq_corr[index] = in[index] * std::exp(std::complex<double>(0.0, -phase));
        const double error = sgn(iq_corr[index].real()) * iq_corr[index].imag()
                           - sgn(iq_corr[index].imag()) * iq_corr[index].real();

        frequency += k2 * error;
        phase += frequency + k1 * error;

        while (phase >= 2.0 * pi_val)
        {
            phase -= 2.0 * pi_val;
        }
        while (phase < 0.0)
        {
            phase += 2.0 * pi_val;
        }
    }

    return iq_corr;
}
