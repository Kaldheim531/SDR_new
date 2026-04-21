#include <algorithm>
#include <cmath>
#include <complex>
#include <fftw3.h>
#include <limits>
#include <vector>

#include "ofdm.h"

namespace
{
std::vector<std::complex<double>> fft_1d_impl(const std::vector<std::complex<double>> &samples, int direction)
{
    if (samples.empty())
    {
        return {};
    }

    std::vector<std::complex<double>> input = samples;
    std::vector<std::complex<double>> output(samples.size());

    fftw_plan plan = fftw_plan_dft_1d(static_cast<int>(samples.size()),
                                      reinterpret_cast<fftw_complex *>(input.data()),
                                      reinterpret_cast<fftw_complex *>(output.data()),
                                      direction,
                                      FFTW_ESTIMATE);
    fftw_execute(plan);
    fftw_destroy_plan(plan);

    if (direction == FFTW_BACKWARD)
    {
        for (std::complex<double> &value : output)
        {
            value /= static_cast<double>(samples.size());
        }
    }

    return output;
}

template <typename T>
void fft_shift(std::vector<T> &samples)
{
    if (samples.empty())
    {
        return;
    }

    std::rotate(samples.begin(), samples.begin() + samples.size() / 2, samples.end());
}

int data_cells_per_symbol(const std::vector<ofdm_cell_t> &grid)
{
    return static_cast<int>(std::count(grid.begin(), grid.end(), ofdm_data));
}
}

std::vector<ofdm_cell_t> create_ofdm_grid(int fft_size, int pilots_count, int guard_size)
{
    if (fft_size <= 0 || guard_size < 0 || 2 * guard_size >= fft_size)
    {
        return {};
    }

    std::vector<ofdm_cell_t> grid(fft_size, ofdm_data);

    for (int index = 0; index < guard_size; ++index)
    {
        grid[index] = ofdm_guard;
        grid[fft_size - index - 1] = ofdm_guard;
    }

    if (pilots_count <= 0)
    {
        return grid;
    }

    const int active_carriers = fft_size - 2 * guard_size;
    if (pilots_count == 1)
    {
        grid[guard_size + active_carriers / 2] = ofdm_pilot;
        return grid;
    }

    const double pilot_step = static_cast<double>(active_carriers - 1) / static_cast<double>(pilots_count - 1);
    for (int pilot_index = 0; pilot_index < pilots_count; ++pilot_index)
    {
        const int carrier_index = guard_size + static_cast<int>(std::lround(pilot_index * pilot_step));
        if (carrier_index >= guard_size && carrier_index < fft_size - guard_size)
        {
            grid[carrier_index] = ofdm_pilot;
        }
    }

    return grid;
}

std::vector<std::complex<double>> map_symbols_to_ofdm_grid(const std::vector<std::complex<double>> &data_symbols,
                                                           const std::vector<ofdm_cell_t> &grid,
                                                           std::complex<double> pilot_value)
{
    const int cells_per_symbol = data_cells_per_symbol(grid);
    if (grid.empty() || cells_per_symbol <= 0)
    {
        return {};
    }

    const int symbol_count = static_cast<int>((data_symbols.size() + cells_per_symbol - 1) / cells_per_symbol);
    std::vector<std::complex<double>> frequency_symbols(symbol_count * grid.size(), std::complex<double>(0.0, 0.0));

    size_t data_index = 0;
    for (int symbol_index = 0; symbol_index < symbol_count; ++symbol_index)
    {
        for (size_t carrier_index = 0; carrier_index < grid.size(); ++carrier_index)
        {
            const size_t output_index = static_cast<size_t>(symbol_index) * grid.size() + carrier_index;
            if (grid[carrier_index] == ofdm_pilot)
            {
                frequency_symbols[output_index] = pilot_value;
            }
            else if (grid[carrier_index] == ofdm_data && data_index < data_symbols.size())
            {
                frequency_symbols[output_index] = data_symbols[data_index++];
            }
        }
    }

    return frequency_symbols;
}

std::vector<std::complex<double>> batch_ifft_1d(const std::vector<std::complex<double>> &frequency_symbols, int fft_size)
{
    if (fft_size <= 0 || frequency_symbols.empty() || frequency_symbols.size() % static_cast<size_t>(fft_size) != 0)
    {
        return {};
    }

    std::vector<std::complex<double>> time_symbols;
    time_symbols.reserve(frequency_symbols.size());

    for (size_t offset = 0; offset < frequency_symbols.size(); offset += static_cast<size_t>(fft_size))
    {
        const std::vector<std::complex<double>> one_symbol(frequency_symbols.begin() + static_cast<long>(offset),
                                                           frequency_symbols.begin() + static_cast<long>(offset + fft_size));
        const std::vector<std::complex<double>> ifft_symbol = fft_1d_impl(one_symbol, FFTW_BACKWARD);
        time_symbols.insert(time_symbols.end(), ifft_symbol.begin(), ifft_symbol.end());
    }

    return time_symbols;
}

std::vector<std::complex<double>> batch_fft_1d(const std::vector<std::complex<double>> &time_symbols, int fft_size)
{
    if (fft_size <= 0 || time_symbols.empty() || time_symbols.size() % static_cast<size_t>(fft_size) != 0)
    {
        return {};
    }

    std::vector<std::complex<double>> frequency_symbols;
    frequency_symbols.reserve(time_symbols.size());

    for (size_t offset = 0; offset < time_symbols.size(); offset += static_cast<size_t>(fft_size))
    {
        const std::vector<std::complex<double>> one_symbol(time_symbols.begin() + static_cast<long>(offset),
                                                           time_symbols.begin() + static_cast<long>(offset + fft_size));
        const std::vector<std::complex<double>> fft_symbol = fft_1d_impl(one_symbol, FFTW_FORWARD);
        frequency_symbols.insert(frequency_symbols.end(), fft_symbol.begin(), fft_symbol.end());
    }

    return frequency_symbols;
}

std::vector<std::complex<double>> add_cyclic_prefix(const std::vector<std::complex<double>> &time_symbols, int fft_size, int cp_size)
{
    if (fft_size <= 0 || cp_size < 0 || time_symbols.empty() || time_symbols.size() % static_cast<size_t>(fft_size) != 0)
    {
        return {};
    }

    const int symbol_count = static_cast<int>(time_symbols.size() / static_cast<size_t>(fft_size));
    std::vector<std::complex<double>> output;
    output.reserve(time_symbols.size() + static_cast<size_t>(symbol_count * cp_size));

    for (int symbol_index = 0; symbol_index < symbol_count; ++symbol_index)
    {
        const size_t base_index = static_cast<size_t>(symbol_index) * fft_size;
        output.insert(output.end(),
                      time_symbols.begin() + static_cast<long>(base_index + fft_size - cp_size),
                      time_symbols.begin() + static_cast<long>(base_index + fft_size));
        output.insert(output.end(),
                      time_symbols.begin() + static_cast<long>(base_index),
                      time_symbols.begin() + static_cast<long>(base_index + fft_size));
    }

    return output;
}

std::vector<double> cyclic_prefix_correlation(const std::vector<std::complex<double>> &samples, int fft_size, int cp_size)
{
    if (fft_size <= 0 || cp_size <= 0 || samples.size() < static_cast<size_t>(fft_size + cp_size))
    {
        return {};
    }

    const size_t metric_size = samples.size() - static_cast<size_t>(fft_size + cp_size) + 1;
    std::vector<double> metric(metric_size, 0.0);

    std::complex<double> correlation(0.0, 0.0);
    double left_energy = 0.0;
    double right_energy = 0.0;

    for (int index = 0; index < cp_size; ++index)
    {
        correlation += samples[index] * std::conj(samples[index + fft_size]);
        left_energy += std::norm(samples[index]);
        right_energy += std::norm(samples[index + fft_size]);
    }

    double denominator = std::sqrt(left_energy * right_energy);
    metric[0] = denominator > 0.0 ? std::abs(correlation) / denominator : 0.0;

    for (size_t index = 1; index < metric_size; ++index)
    {
        correlation = correlation
                    - samples[index - 1] * std::conj(samples[index + fft_size - 1])
                    + samples[index + cp_size - 1] * std::conj(samples[index + fft_size + cp_size - 1]);

        left_energy = left_energy - std::norm(samples[index - 1]) + std::norm(samples[index + cp_size - 1]);
        right_energy = right_energy - std::norm(samples[index + fft_size - 1]) + std::norm(samples[index + fft_size + cp_size - 1]);

        denominator = std::sqrt(left_energy * right_energy);
        metric[index] = denominator > 0.0 ? std::abs(correlation) / denominator : 0.0;
    }

    return metric;
}

std::vector<int> detect_ofdm_symbol_starts(const std::vector<double> &cp_metric, int fft_size, int cp_size, int max_symbols)
{
    if (cp_metric.empty())
    {
        return {};
    }

    const int symbol_span = fft_size + cp_size;
    const double max_value = *std::max_element(cp_metric.begin(), cp_metric.end());
    const double threshold = max_value * 0.85;
    std::vector<int> symbol_starts;

    for (size_t index = 1; index + 1 < cp_metric.size(); ++index)
    {
        if (cp_metric[index] < threshold)
        {
            continue;
        }

        if (cp_metric[index] < cp_metric[index - 1] || cp_metric[index] < cp_metric[index + 1])
        {
            continue;
        }

        if (!symbol_starts.empty() && static_cast<int>(index) - symbol_starts.back() < symbol_span / 2)
        {
            if (cp_metric[index] > cp_metric[static_cast<size_t>(symbol_starts.back())])
            {
                symbol_starts.back() = static_cast<int>(index);
            }
            continue;
        }

        symbol_starts.push_back(static_cast<int>(index));
    }

    if (symbol_starts.empty())
    {
        symbol_starts.push_back(static_cast<int>(std::distance(cp_metric.begin(),
                                                               std::max_element(cp_metric.begin(), cp_metric.end()))));
    }

    if (max_symbols > 0 && symbol_starts.size() > static_cast<size_t>(max_symbols))
    {
        symbol_starts.resize(static_cast<size_t>(max_symbols));
    }

    return symbol_starts;
}

double estimate_cfo_from_cp(const std::vector<std::complex<double>> &samples,
                            const std::vector<int> &symbol_starts,
                            int fft_size,
                            int cp_size,
                            double sample_rate)
{
    if (samples.empty() || symbol_starts.empty() || fft_size <= 0 || cp_size <= 0 || sample_rate <= 0.0)
    {
        return 0.0;
    }

    std::complex<double> correlation(0.0, 0.0);

    for (int symbol_start : symbol_starts)
    {
        if (symbol_start < 0 || symbol_start + fft_size + cp_size > static_cast<int>(samples.size()))
        {
            continue;
        }

        for (int cp_index = 0; cp_index < cp_size; ++cp_index)
        {
            correlation += samples[symbol_start + cp_index] * std::conj(samples[symbol_start + fft_size + cp_index]);
        }
    }

    if (std::abs(correlation) == 0.0)
    {
        return 0.0;
    }

    return -std::arg(correlation) * sample_rate / (2.0 * M_PI * static_cast<double>(fft_size));
}

std::vector<std::complex<double>> remove_cyclic_prefix(const std::vector<std::complex<double>> &samples,
                                                       const std::vector<int> &symbol_starts,
                                                       int fft_size,
                                                       int cp_size)
{
    if (samples.empty() || symbol_starts.empty() || fft_size <= 0 || cp_size < 0)
    {
        return {};
    }

    std::vector<std::complex<double>> output;
    output.reserve(symbol_starts.size() * static_cast<size_t>(fft_size));

    for (int symbol_start : symbol_starts)
    {
        if (symbol_start < 0 || symbol_start + cp_size + fft_size > static_cast<int>(samples.size()))
        {
            continue;
        }

        output.insert(output.end(),
                      samples.begin() + symbol_start + cp_size,
                      samples.begin() + symbol_start + cp_size + fft_size);
    }

    return output;
}

std::vector<std::complex<double>> extract_ofdm_data_symbols(const std::vector<std::complex<double>> &frequency_symbols,
                                                            const std::vector<ofdm_cell_t> &grid)
{
    if (frequency_symbols.empty() || grid.empty() || frequency_symbols.size() % grid.size() != 0)
    {
        return {};
    }

    std::vector<std::complex<double>> data_symbols;
    data_symbols.reserve(static_cast<size_t>(data_cells_per_symbol(grid)) * (frequency_symbols.size() / grid.size()));

    for (size_t symbol_offset = 0; symbol_offset < frequency_symbols.size(); symbol_offset += grid.size())
    {
        for (size_t carrier_index = 0; carrier_index < grid.size(); ++carrier_index)
        {
            if (grid[carrier_index] == ofdm_data)
            {
                data_symbols.push_back(frequency_symbols[symbol_offset + carrier_index]);
            }
        }
    }

    return data_symbols;
}

std::vector<double> build_frequency_axis(int fft_size, double sample_rate)
{
    if (fft_size <= 0 || sample_rate <= 0.0)
    {
        return {};
    }

    std::vector<double> frequency_axis(static_cast<size_t>(fft_size));
    const double frequency_step = sample_rate / static_cast<double>(fft_size);
    const int frequency_shift = fft_size / 2;

    for (int index = 0; index < fft_size; ++index)
    {
        frequency_axis[static_cast<size_t>(index)] = (static_cast<double>(index - frequency_shift)) * frequency_step;
    }

    return frequency_axis;
}

std::vector<double> compute_power_spectrum_db(const std::vector<std::complex<double>> &samples,
                                              double sample_rate,
                                              std::vector<double> &frequency_axis)
{
    if (samples.empty() || sample_rate <= 0.0)
    {
        frequency_axis.clear();
        return {};
    }

    std::vector<std::complex<double>> spectrum = fft_1d_impl(samples, FFTW_FORWARD);
    fft_shift(spectrum);
    frequency_axis = build_frequency_axis(static_cast<int>(spectrum.size()), sample_rate);

    std::vector<double> power_db(spectrum.size());
    for (size_t index = 0; index < spectrum.size(); ++index)
    {
        power_db[index] = 20.0 * std::log10(std::abs(spectrum[index]) + std::numeric_limits<double>::epsilon());
    }

    return power_db;
}
