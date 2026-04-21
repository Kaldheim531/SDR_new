#include <vector>
#include <complex>

std::vector<std::complex<double>> coarse_freq_sync(std::vector<std::complex<double>> &in, double coarse_freq, int buffer_size, int sample_rate);
double coarse_max_freq_calculation(std::vector<std::complex<double>> &in, int buffer_size, int sample_rate);
std::vector<std::complex<double>> apply_frequency_offset(const std::vector<std::complex<double>> &samples, double frequency_hz, double sample_rate);
double estimate_normalized_cfo_from_repeated_preamble(const std::vector<std::complex<double>> &samples, int preamble_length, int channel_length);
std::vector<std::complex<double>> correct_frequency_offset(const std::vector<std::complex<double>> &samples, double normalized_frequency_offset);
std::vector<std::complex<double>> costas_loop(std::vector<std::complex<double>> &in);
std::vector<std::complex<double>> costas_loop_bpsk(const std::vector<std::complex<double>>& samples);
