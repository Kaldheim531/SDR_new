#pragma once

#include <complex>
#include <vector>

enum ofdm_cell_t
{
    ofdm_guard = 0,
    ofdm_data = 1,
    ofdm_pilot = 2
};

std::vector<ofdm_cell_t> create_ofdm_grid(int fft_size, int pilots_count, int guard_size);
std::vector<std::complex<double>> map_symbols_to_ofdm_grid(const std::vector<std::complex<double>> &data_symbols,
                                                           const std::vector<ofdm_cell_t> &grid,
                                                           std::complex<double> pilot_value);
std::vector<std::complex<double>> batch_ifft_1d(const std::vector<std::complex<double>> &frequency_symbols, int fft_size);
std::vector<std::complex<double>> batch_fft_1d(const std::vector<std::complex<double>> &time_symbols, int fft_size);
std::vector<std::complex<double>> add_cyclic_prefix(const std::vector<std::complex<double>> &time_symbols, int fft_size, int cp_size);
std::vector<double> cyclic_prefix_correlation(const std::vector<std::complex<double>> &samples, int fft_size, int cp_size);
std::vector<int> detect_ofdm_symbol_starts(const std::vector<double> &cp_metric, int fft_size, int cp_size, int max_symbols);
double estimate_cfo_from_cp(const std::vector<std::complex<double>> &samples,
                            const std::vector<int> &symbol_starts,
                            int fft_size,
                            int cp_size,
                            double sample_rate);
std::vector<std::complex<double>> remove_cyclic_prefix(const std::vector<std::complex<double>> &samples,
                                                       const std::vector<int> &symbol_starts,
                                                       int fft_size,
                                                       int cp_size);
std::vector<std::complex<double>> extract_ofdm_data_symbols(const std::vector<std::complex<double>> &frequency_symbols,
                                                            const std::vector<ofdm_cell_t> &grid);
std::vector<double> build_frequency_axis(int fft_size, double sample_rate);
std::vector<double> compute_power_spectrum_db(const std::vector<std::complex<double>> &samples,
                                              double sample_rate,
                                              std::vector<double> &frequency_axis);
