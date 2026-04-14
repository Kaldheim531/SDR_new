#include <iostream>
#include <vector>
#include <complex.h>
#include <numbers> 
#include <numeric>
#include <algorithm>

#include <fftw3.h>

#include "math_operations.h"


std::vector<std::complex<double>> coarse_freq_sync(std::vector<std::complex<double>> &samples, double coarse_freq, int buffer_size, int sample_rate)
{
    std::vector<std::complex<double>> out;
    out.resize(buffer_size);
    double Ts = 1.0f / sample_rate;
    std::vector<double> times = arange(0.0f, (double)(Ts * buffer_size), Ts);
    for (int i = 0; i < buffer_size; i++)
    {
        std::complex<double> val = std::complex<double>(0.0, -1.0f * 2.0 * M_PI * (coarse_freq) * times[i]);
        out[i] = samples[i] * std::exp(val);
    }
    return out;
}

double coarse_max_freq_calculation(std::vector<std::complex<double>> &samples, int buffer_size, int sample_rate)
{
    std::vector<std::complex<double>> fft_out_samples;
    std::vector<std::complex<double>> fft_in_samples;
    std::vector<double> fft_out_abs;
    std::vector<std::complex<double>> matched_squared_samples;
    fft_out_samples.resize(buffer_size);
    fft_in_samples.resize(buffer_size);
    fft_out_abs.resize(buffer_size);
    matched_squared_samples.resize(buffer_size);

    double Ts = 1.0f / sample_rate;
    std::transform(samples.begin(),
                   samples.end(),
                   matched_squared_samples.begin(),
                   [](const std::complex<double>& z){ return std::pow(z, 2); });

    fftw_plan p = fftw_plan_dft_1d(buffer_size, 
                                   reinterpret_cast<fftw_complex*>(matched_squared_samples.data()), 
                                   reinterpret_cast<fftw_complex*>(fft_out_samples.data()), 
                                   FFTW_FORWARD, 
                                   FFTW_ESTIMATE);
    fftw_execute(p);
    std::transform(fft_out_samples.begin(),
                   fft_out_samples.end(),
                   fft_out_abs.begin(),
                   [](const std::complex<double>& z){ return std::abs(z); });

    fftshift_1d(fft_out_abs, buffer_size);
    std::vector<double> freqs = arange( (-1) * sample_rate/2.0f, (1) * sample_rate/2.0f, (double)(sample_rate / buffer_size));
    
    std::vector<double>::iterator max_freq_ind = std::max_element(fft_out_abs.begin(), fft_out_abs.end());
    int index = std::distance(fft_out_abs.begin(), max_freq_ind);

    return freqs[index] / 2.0;
}

std::vector<std::complex<double>> costas_loop_bpsk(const std::vector<std::complex<double>>& samples) {
    int N = samples.size();
    double phase = 0.0f;
    double freq = 0.0f;
    double alpha = 8.0f;
    double beta = 0.02f;
    std::vector<std::complex<double>> out;
    out.resize(N);

    for (int i = 0; i < N; ++i) {
        std::complex<double> exp_term = std::complex<double>(0.0, -1.0f * phase);
        out[i] = samples[i] * std::exp(exp_term);
        double error = out[i].real() * out[i].imag();
        freq += (beta * error);
        // freq_log.push_back(freq * sampling_rate / (2 * M_PI));
        phase += freq + (alpha * error);
        while (phase >= 2 * M_PI){
            phase -= 2 * M_PI;
        } 
        while (phase < 0){
            phase += 2 * M_PI;
        }
    }
    return out;
}

std::vector<std::complex<double>> costas_loop(std::vector<std::complex<double>> &in)
{
    std::vector<std::complex<double>> iq_corr;
    iq_corr.resize(in.size());
    double pi_val = std::numbers::pi;
    double K1, K2, omega = 0.0, phi = 0.0;
    double BnTs = 0.00001;
    int Nsps = 1;
    double Kp = 0.00065;
    double zeta = sqrt(2) / 2;

    double theta = (BnTs / Nsps) / (zeta + (0.25 / zeta));
    K1 = -4 * zeta * theta / ( (1 + 2 * zeta * theta + pow(theta,2)) * Kp);
    K2 = -4 * pow(theta,2) / ( (1 + 2 * zeta * theta + pow(theta,2))* Kp);

    const std::complex<double> imag_unit(0.0, 1.0);

    double error;
    double integrator = 0.0;
    for (int i = 0; i < (int)in.size(); i++)
    {
        iq_corr[i] = in[i] * std::exp(imag_unit * omega);
        error = sgn(iq_corr[i].real()) * iq_corr[i].imag() - sgn(iq_corr[i].imag()) * iq_corr[i].real();
        // пропорциональная + интегральная ветви
        phi = error * K1;
        integrator += error * K2;
        omega += phi + integrator;
        while(omega >= 2 * pi_val){
            omega -= 2 * pi_val;
        }
        while(omega < 0){
            omega += 2 * pi_val;
        }
    }
    return iq_corr;
}

// Оценка нормированного частотного смещения по преамбуле.
// Алгоритм: epsilon_hat = arg( sum_{l=L}^{Nt-1} y[l+Nt] * conj(y[l]) ) / (2*pi*Nt)
double estimate_freq_offset(const std::vector<std::complex<double>> &preamble, int Nt, int L)
{
    if ((int)preamble.size() < 2 * Nt) {
        return 0.0;
    }
    std::complex<double> sum(0.0, 0.0);
    for (int l = L; l < Nt; l++) {
        sum += preamble[l + Nt] * std::conj(preamble[l]);
    }
    return std::arg(sum) / (2.0 * M_PI * Nt);
}

// Коррекция частотного смещения: y_hat[n] = exp(-j*2*pi*epsilon_hat*n) * y[n]
std::vector<std::complex<double>> correct_freq_offset(const std::vector<std::complex<double>> &samples, double epsilon_hat)
{
    std::vector<std::complex<double>> out(samples.size());
    for (int n = 0; n < (int)samples.size(); n++) {
        std::complex<double> corr(0.0, -2.0 * M_PI * epsilon_hat * n);
        out[n] = samples[n] * std::exp(corr);
    }
    return out;
}