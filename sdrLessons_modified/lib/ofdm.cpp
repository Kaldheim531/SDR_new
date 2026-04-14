#include "ofdm.h"
#include <fftw3.h>
#include <cmath>
#include <stdexcept>

// Обёртка над ОБПФ через fftw3 (размер N)
static std::vector<std::complex<double>> run_ifft(const std::vector<std::complex<double>> &in, int N)
{
    std::vector<std::complex<double>> out(N);

    fftw_complex *fin  = (fftw_complex*) fftw_malloc(sizeof(fftw_complex) * N);
    fftw_complex *fout = (fftw_complex*) fftw_malloc(sizeof(fftw_complex) * N);

    for (int k = 0; k < N; k++) {
        fin[k][0] = in[k].real();
        fin[k][1] = in[k].imag();
    }

    fftw_plan p = fftw_plan_dft_1d(N, fin, fout, FFTW_BACKWARD, FFTW_ESTIMATE);
    fftw_execute(p);

    // ОБПФ fftw не нормирует — делаем сами на 1/N
    for (int n = 0; n < N; n++) {
        out[n] = std::complex<double>(fout[n][0] / N, fout[n][1] / N);
    }

    fftw_destroy_plan(p);
    fftw_free(fin);
    fftw_free(fout);
    return out;
}

// Обёртка над БПФ через fftw3 (размер N)
static std::vector<std::complex<double>> run_fft(const std::vector<std::complex<double>> &in, int N)
{
    std::vector<std::complex<double>> out(N);

    fftw_complex *fin  = (fftw_complex*) fftw_malloc(sizeof(fftw_complex) * N);
    fftw_complex *fout = (fftw_complex*) fftw_malloc(sizeof(fftw_complex) * N);

    for (int n = 0; n < N; n++) {
        fin[n][0] = in[n].real();
        fin[n][1] = in[n].imag();
    }

    fftw_plan p = fftw_plan_dft_1d(N, fin, fout, FFTW_FORWARD, FFTW_ESTIMATE);
    fftw_execute(p);

    for (int k = 0; k < N; k++) {
        out[k] = std::complex<double>(fout[k][0], fout[k][1]);
    }

    fftw_destroy_plan(p);
    fftw_free(fin);
    fftw_free(fout);
    return out;
}

std::vector<std::complex<double>> ofdm_modulate(
    const std::vector<std::complex<double>> &symbols,
    const ofdm_params_t &params)
{
    int Nc     = params.Nc;
    int cp_len = params.cp_len;

    if ((int)symbols.size() != Nc) {
        throw std::invalid_argument("ofdm_modulate: symbols.size() must equal Nc");
    }

    // Обратное БПФ: время = ОБПФ(частота)
    std::vector<std::complex<double>> time_samples = run_ifft(symbols, Nc);

    // Добавляем циклический префикс — копируем конец символа в начало
    std::vector<std::complex<double>> out(Nc + cp_len);
    for (int i = 0; i < cp_len; i++) {
        out[i] = time_samples[Nc - cp_len + i];
    }
    for (int i = 0; i < Nc; i++) {
        out[cp_len + i] = time_samples[i];
    }
    return out;
}

std::vector<std::complex<double>> ofdm_demodulate(
    const std::vector<std::complex<double>> &samples,
    const ofdm_params_t &params)
{
    int Nc     = params.Nc;
    int cp_len = params.cp_len;

    // Удаляем циклический префикс (если длина входа >= Nc + cp_len)
    std::vector<std::complex<double>> data(Nc);
    int offset = (int)samples.size() >= Nc + cp_len ? cp_len : 0;
    for (int i = 0; i < Nc; i++) {
        data[i] = samples[offset + i];
    }

    // Прямое БПФ
    return run_fft(data, Nc);
}

std::vector<std::complex<double>> ofdm_frame_tx(
    const std::vector<int> &data_bits,
    const ofdm_params_t &params)
{
    int Nc     = params.Nc;
    int cp_len = params.cp_len;
    int sym_len = Nc + cp_len;

    // Сколько полных OFDM символов влезает в биты (BPSK: 1 бит / поднесущую)
    int num_symbols = (int)data_bits.size() / Nc;
    std::vector<std::complex<double>> frame;
    frame.reserve(num_symbols * sym_len);

    for (int s = 0; s < num_symbols; s++) {
        std::vector<std::complex<double>> syms(Nc);
        for (int k = 0; k < Nc; k++) {
            int bit = data_bits[s * Nc + k];
            syms[k] = std::complex<double>(bit == 1 ? 1.0 : -1.0, 0.0);
        }
        auto ofdm_sym = ofdm_modulate(syms, params);
        frame.insert(frame.end(), ofdm_sym.begin(), ofdm_sym.end());
    }
    return frame;
}

std::vector<int> ofdm_frame_rx(
    const std::vector<std::complex<double>> &samples,
    const ofdm_params_t &params,
    int num_symbols)
{
    int Nc     = params.Nc;
    int cp_len = params.cp_len;
    int sym_len = Nc + cp_len;

    std::vector<int> bits;
    bits.reserve(num_symbols * Nc);

    for (int s = 0; s < num_symbols; s++) {
        int start = s * sym_len;
        if (start + sym_len > (int)samples.size()) break;

        std::vector<std::complex<double>> sym_samples(
            samples.begin() + start,
            samples.begin() + start + sym_len);

        auto freq_domain = ofdm_demodulate(sym_samples, params);

        // BPSK решение: знак вещественной части
        for (int k = 0; k < Nc; k++) {
            bits.push_back(freq_domain[k].real() >= 0.0 ? 1 : 0);
        }
    }
    return bits;
}
