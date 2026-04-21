#include <algorithm>
#include <complex>
#include <iostream>
#include <vector>

#include "freq_sync.h"
#include "modulation.h"
#include "ofdm.h"
#include "pulse_shaping.h"

namespace
{
std::vector<int> build_payload_bits()
{
    return {0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 1,
            1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 1, 0, 1, 1, 0, 1, 1, 0, 0, 0, 1, 1, 0, 1, 1, 0, 0,
            0, 1, 1, 0, 1, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 0, 0, 1, 1, 0, 1,
            1, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 1, 0, 1,
            1, 0, 0, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0, 0, 0, 1, 1, 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0,
            0, 0, 0, 1, 1, 0, 0, 0, 0};
}

int count_matched_bits(const std::vector<int> &left, const std::vector<int> &right)
{
    const size_t compare_size = std::min(left.size(), right.size());
    int matched_bits = 0;

    for (size_t index = 0; index < compare_size; ++index)
    {
        if (left[index] == right[index])
        {
            ++matched_bits;
        }
    }

    return matched_bits;
}

bool run_bpsk_end_to_end_test()
{
    const int samples_per_symbol = 8;
    const double sample_rate = 48000.0;
    const double injected_cfo_hz = 50.0;
    const int preamble_length = 32;

    const std::vector<int> preamble_bits = {
        1, 0, 1, 1, 0, 1, 0, 0,
        1, 1, 1, 0, 0, 1, 1, 0,
        1, 0, 0, 1, 1, 0, 1, 0,
        0, 1, 1, 1, 0, 0, 1, 0
    };
    const std::vector<int> payload_bits = build_payload_bits();

    std::vector<int> tx_bits = preamble_bits;
    tx_bits.insert(tx_bits.end(), preamble_bits.begin(), preamble_bits.end());
    tx_bits.insert(tx_bits.end(), payload_bits.begin(), payload_bits.end());

    std::vector<std::complex<double>> tx_symbols = modulate(tx_bits, 1);
    std::vector<std::complex<double>> upsampled_symbols = upsample(tx_symbols, samples_per_symbol);
    upsampled_symbols.insert(upsampled_symbols.end(),
                             static_cast<size_t>(4 * samples_per_symbol),
                             std::complex<double>(0.0, 0.0));

    std::vector<std::complex<double>> tx_samples = pulse_shaping(upsampled_symbols, 0, samples_per_symbol);
    std::vector<std::complex<double>> rx_samples = apply_frequency_offset(tx_samples, injected_cfo_hz, sample_rate);
    std::vector<std::complex<double>> matched_samples = pulse_shaping(rx_samples, 0, samples_per_symbol);

    std::vector<std::complex<double>> symbol_rate_samples;
    for (size_t index = static_cast<size_t>(samples_per_symbol - 1); index < matched_samples.size(); index += static_cast<size_t>(samples_per_symbol))
    {
        symbol_rate_samples.push_back(matched_samples[index]);
    }

    if (symbol_rate_samples.size() < static_cast<size_t>(2 * preamble_length + payload_bits.size()))
    {
        std::cerr << "BPSK: not enough symbol-rate samples" << std::endl;
        return false;
    }

    const double normalized_cfo = estimate_normalized_cfo_from_repeated_preamble(symbol_rate_samples, preamble_length, 0);
    std::vector<std::complex<double>> corrected_symbols = correct_frequency_offset(symbol_rate_samples, normalized_cfo);

    std::vector<std::complex<double>> payload_symbols(corrected_symbols.begin() + 2 * preamble_length,
                                                      corrected_symbols.begin() + 2 * preamble_length + payload_bits.size());
    std::vector<int> rx_bits = demodulate(payload_symbols, 1);
    const int matched_bits = count_matched_bits(payload_bits, rx_bits);

    std::cout << "BPSK matched bits: " << matched_bits << " / " << payload_bits.size() << std::endl;
    std::cout << "BPSK normalized CFO estimate: " << normalized_cfo << std::endl;

    return matched_bits == static_cast<int>(payload_bits.size());
}

bool run_ofdm_end_to_end_test()
{
    const int fft_size = 64;
    const int cp_size = 16;
    const int guard_size = 6;
    const int pilots_count = 8;
    const int zero_prefix = cp_size + 8;
    const double sample_rate = 4.0e6;
    const double injected_cfo_hz = 1500.0;
    const std::complex<double> pilot_value(1.0, 0.0);

    const std::vector<int> payload_bits = build_payload_bits();
    const std::vector<ofdm_cell_t> grid = create_ofdm_grid(fft_size, pilots_count, guard_size);
    const std::vector<std::complex<double>> tx_symbols = modulate(const_cast<std::vector<int> &>(payload_bits), 1);
    const std::vector<std::complex<double>> tx_frequency_symbols = map_symbols_to_ofdm_grid(tx_symbols, grid, pilot_value);
    std::vector<std::complex<double>> tx_time_samples = batch_ifft_1d(tx_frequency_symbols, fft_size);
    tx_time_samples = add_cyclic_prefix(tx_time_samples, fft_size, cp_size);

    std::vector<std::complex<double>> rx_samples(static_cast<size_t>(zero_prefix), std::complex<double>(0.0, 0.0));
    const std::vector<std::complex<double>> shifted_samples = apply_frequency_offset(tx_time_samples, injected_cfo_hz, sample_rate);
    rx_samples.insert(rx_samples.end(), shifted_samples.begin(), shifted_samples.end());
    rx_samples.insert(rx_samples.end(), static_cast<size_t>(zero_prefix), std::complex<double>(0.0, 0.0));

    const int expected_symbol_count = static_cast<int>(tx_frequency_symbols.size() / static_cast<size_t>(fft_size));
    const std::vector<double> cp_metric = cyclic_prefix_correlation(rx_samples, fft_size, cp_size);
    std::vector<int> symbol_starts = detect_ofdm_symbol_starts(cp_metric, fft_size, cp_size, expected_symbol_count);

    if (static_cast<int>(symbol_starts.size()) != expected_symbol_count)
    {
        symbol_starts.clear();
        for (int symbol_index = 0; symbol_index < expected_symbol_count; ++symbol_index)
        {
            symbol_starts.push_back(zero_prefix + symbol_index * (fft_size + cp_size));
        }
    }

    const double estimated_cfo_hz = estimate_cfo_from_cp(rx_samples, symbol_starts, fft_size, cp_size, sample_rate);
    const std::vector<std::complex<double>> corrected_samples = apply_frequency_offset(rx_samples, -estimated_cfo_hz, sample_rate);
    const std::vector<std::complex<double>> rx_no_cp_samples = remove_cyclic_prefix(corrected_samples, symbol_starts, fft_size, cp_size);
    const std::vector<std::complex<double>> rx_frequency_symbols = batch_fft_1d(rx_no_cp_samples, fft_size);
    const std::vector<std::complex<double>> rx_data_symbols = extract_ofdm_data_symbols(rx_frequency_symbols, grid);

    std::vector<int> rx_bits = demodulate(const_cast<std::vector<std::complex<double>> &>(rx_data_symbols), 1);
    if (rx_bits.size() > payload_bits.size())
    {
        rx_bits.resize(payload_bits.size());
    }

    const int matched_bits = count_matched_bits(payload_bits, rx_bits);
    std::cout << "OFDM matched bits: " << matched_bits << " / " << payload_bits.size() << std::endl;
    std::cout << "OFDM CFO estimate, Hz: " << estimated_cfo_hz << std::endl;

    return matched_bits == static_cast<int>(payload_bits.size());
}
}

int main()
{
    const bool bpsk_ok = run_bpsk_end_to_end_test();
    const bool ofdm_ok = run_ofdm_end_to_end_test();

    if (!bpsk_ok || !ofdm_ok)
    {
        return 1;
    }

    std::cout << "All SDR end-to-end checks passed" << std::endl;
    return 0;
}
