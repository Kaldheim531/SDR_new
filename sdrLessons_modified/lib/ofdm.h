#pragma once
#include <vector>
#include <complex>

// Параметры OFDM символа
struct ofdm_params_t {
    int Nc;       // количество поднесущих
    int cp_len;   // длина циклического префикса в отсчётах
};

// Формирование одного OFDM символа через ОБПФ.
// symbols — вектор из Nc комплексных символов (QAM/BPSK) для каждой поднесущей.
// Возвращает отсчёты OFDM символа длиной Nc+cp_len.
std::vector<std::complex<double>> ofdm_modulate(
    const std::vector<std::complex<double>> &symbols,
    const ofdm_params_t &params);

// Приём одного OFDM символа через БПФ.
// samples — вектор отсчётов длиной Nc+cp_len (или Nc, если CP уже удалён).
// Возвращает вектор Nc комплексных символов на поднесущих.
std::vector<std::complex<double>> ofdm_demodulate(
    const std::vector<std::complex<double>> &samples,
    const ofdm_params_t &params);

// Формирование кадра из нескольких OFDM символов.
// data_bits — биты данных (BPSK: 1 бит / поднесущую).
// Возвращает непрерывный вектор отсчётов (все символы подряд).
std::vector<std::complex<double>> ofdm_frame_tx(
    const std::vector<int> &data_bits,
    const ofdm_params_t &params);

// Демодуляция кадра OFDM (BPSK на каждой поднесущей).
std::vector<int> ofdm_frame_rx(
    const std::vector<std::complex<double>> &samples,
    const ofdm_params_t &params,
    int num_symbols);
