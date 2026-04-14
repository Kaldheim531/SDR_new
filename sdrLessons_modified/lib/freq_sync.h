#include <vector>
#include <complex.h>

std::vector<std::complex<double>> coarse_freq_sync(std::vector<std::complex<double>> &in, double coarse_freq, int buffer_size, int sample_rate);
double coarse_max_freq_calculation(std::vector<std::complex<double>> &in, int buffer_size, int sample_rate);
std::vector<std::complex<double>> costas_loop(std::vector<std::complex<double>> &in);
std::vector<std::complex<double>> costas_loop_bpsk(const std::vector<std::complex<double>>& samples);

// Оценка нормированного частотного смещения по двум одинаковым половинам преамбулы.
// preamble — отсчёты сигнала на выходе СФ, начиная с начала преамбулы (длина >= 2*Nt).
// Nt — длина одной половины преамбулы в отсчётах.
// L  — начальный индекс суммирования (задержка канала, 1 или 2).
// Возвращает нормированное смещение epsilon = fo * T.
double estimate_freq_offset(const std::vector<std::complex<double>> &preamble, int Nt, int L = 1);

// Применяет коррекцию частотного смещения к вектору отсчётов.
// epsilon_hat — оценка нормированного смещения.
std::vector<std::complex<double>> correct_freq_offset(const std::vector<std::complex<double>> &samples, double epsilon_hat);