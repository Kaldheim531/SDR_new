#include <SoapySDR/Device.h>
#include <SoapySDR/Formats.h>
#include <stdio.h> //printf
#include <stdlib.h> //free
#include <stdint.h>
#include <complex>
#include <vector>

#include "ofdm.h"

#define BUFFER_SIZE 1920 * 2

typedef struct sdr_config_s{
    const char *name; // usb or ip adress
    bool is_tx;
    int buffer_size;
    double tx_bandwidth;
    double tx_sample_rate;
    double tx_carrier_freq;
    double tx_gain;

    double rx_bandwidth;
    double rx_sample_rate;
    double rx_carrier_freq;
    double rx_gain;
    size_t channels[1] = {0} ;
} sdr_config_t;

typedef struct sdr_phy_s{
    int Nsps = 16;
    long long rx_timeNs;
    int16_t pluto_rx_buffer[2 * BUFFER_SIZE];
    int16_t pluto_tx_buffer[2 * BUFFER_SIZE];
    std::vector< std::complex<double> > raw_samples;
    std::vector< std::complex<double> > matched_samples;
    std::vector< std::complex<double> > cfo_corrected_samples;
    std::vector< std::complex<double> > symb_sync_samples;
    std::vector< std::complex<double> > costas_sync_samples;
    std::vector<double> spectrum_freq_hz;
    std::vector<double> spectrum_db;
    double estimated_cfo_hz = 0.0;
} sdr_phy_t;

typedef struct ofdm_config_s{
    bool enabled = false;
    int fft_size = 64;
    int cp_size = 16;
    int guard_size = 6;
    int pilots_count = 8;
    double pilot_real = 1.0;
    double pilot_imag = 0.0;
} ofdm_config_t;

typedef struct test_set_s{
    int Nbit = 10;
    int N;
    int MO = 1;
    int symb_size = 16;
    std::vector<int> xAxis;
    std::vector<int> xAxis_upsampled;
    std::vector<int> barker;
    std::vector<int> bit_array = {0, 1, 1, 0, 1, 1, 0, 0, 0, 1};

    std::vector<std::complex<double>> modulated_array;
    std::vector<std::complex<double>> upsampled_bit_array;
    std::vector<std::complex<double>> pulse_shaped;
    std::vector<std::complex<int>> samples_to_tx;

    std::vector<std::complex<double>> channel_samples;
    std::vector<std::complex<double>> matched_samples;
    std::vector<std::complex<double>> coarsed_samples;
    std::vector<std::complex<double>> cfo_corrected_samples;
    std::vector<std::complex<double>> shifted_before_cl;
    std::vector<std::complex<double>> matched_squared_samples;
    std::vector<std::complex<double>> ted_samples;
    std::vector<std::complex<double>> quantalph;
    std::vector<std::complex<double>> costas_samples;
    std::vector<std::complex<double>> fft_in_samples;
    std::vector<std::complex<double>> fft_out_samples;
    std::vector<int> demod_bit_array;
    std::vector<double> barker_corr_real;
    std::vector<double> barker_corr_imag;
    std::vector<std::complex<double>> barker_correlation;
    std::vector<double> fft_out_abs;
    std::vector<int> ted_err_idx;
    std::vector<int> ted_indexes; 
    double estimated_cfo_hz = 0.0;
} test_set_t;

typedef struct ofdm_test_state_s{
    std::vector<int> tx_bits;
    std::vector<int> rx_bits;
    std::vector<ofdm_cell_t> grid;
    std::vector<std::complex<double>> tx_symbols;
    std::vector<std::complex<double>> tx_frequency_symbols;
    std::vector<std::complex<double>> tx_time_samples;
    std::vector<std::complex<double>> rx_samples;
    std::vector<std::complex<double>> cfo_corrected_samples;
    std::vector<std::complex<double>> rx_no_cp_samples;
    std::vector<std::complex<double>> rx_frequency_symbols;
    std::vector<std::complex<double>> rx_data_symbols;
    std::vector<double> cp_metric;
    std::vector<double> spectrum_freq_hz;
    std::vector<double> spectrum_db;
    std::vector<int> symbol_starts;
    double injected_cfo_hz = 0.0;
    double estimated_cfo_hz = 0.0;
    int matched_bits = 0;
} ofdm_test_state_t;

// Инициализация
typedef struct sdr_global_s{
    bool running;
    test_set_t test_set;
    test_set_t test_rx_sdr;
    test_set_t test_bpsk_barker13;
    ofdm_config_t ofdm_config;
    ofdm_test_state_t ofdm_test;
    sdr_config_t sdr_config;
    sdr_phy_t phy;
    SoapySDRDevice *sdr;
    SoapySDRStream *rxStream;
    SoapySDRStream *txStream;
} sdr_global_t;



struct SoapySDRDevice *setup_pluto_sdr(sdr_config_t *config);
struct SoapySDRStream *setup_stream(struct SoapySDRDevice *sdr, sdr_config_t *config, bool isRx);

void close_pluto_sdr(sdr_global_t *sdr);

// Работа с буфферами
void fill_test_tx_buffer(int16_t *buffer, int size);

// Преобразование сэмплов из двух массивов (I[N], Q[N]) в вид Pluto (buff[N*2] = {I, Q, I, Q, ..., I, Q})
void transform_to_pluto_type_smples(std::vector<double> &I_part, std::vector<double> &Q_part, int16_t *buffer);
void transform_from_pluto_type_samples(std::vector<double> &I_part, std::vector<double> &Q_part, int16_t *buffer);

void prepare_test_tx_buffer(sdr_global_t *sdr);
void calculate_test_set(sdr_global_t *sdr);
void test_rx_sdr(sdr_global_t *sdr);
void test_rx_bpsk_barker13(sdr_global_t *sdr);
void run_reference_ofdm_test(sdr_global_t *sdr);

void run_sdr(sdr_global_t *sdr);
