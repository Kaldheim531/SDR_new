#include <fftw3.h>
#include <stdio.h> //printf
#include <stdlib.h> //free
#include <stdint.h>
#include <complex>
#include <vector>
#include <iostream> 
#include <cstdint>
#include <numeric>
#include <algorithm>
#include <cmath>

#include <SoapySDR/Device.h>
#include <SoapySDR/Formats.h>

#include "bit_generation.h"
#include "pulse_shaping.h"
#include "modulation.h"
#include "math_operations.h"
#include "freq_sync.h"
#include "time_sync.h"
#include "ofdm.h"
#include "test_rx_samples_pam_qam4_2_barker13.h"
#include "test_rx_samples_bpsk_barker13.h"
#include "pluto_sdr_lib.h"

namespace
{
std::vector<int> build_hello_sibguti_bits()
{
    return {0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 1,
            1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0, 1, 0, 1, 1, 0, 1, 1, 0, 0, 0, 1, 1, 0, 1, 1, 0, 0,
            0, 1, 1, 0, 1, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 0, 0, 1, 1, 0, 1,
            1, 1, 1, 0, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 1, 0, 1,
            1, 0, 0, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0, 0, 0, 1, 1, 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 0,
            0, 0, 0, 1, 1, 0, 0, 0, 0};
}

std::vector<std::complex<double>> build_barker13_sequence()
{
    const std::vector<int> barker_real = {1, 1, 1, 1, 1, -1, -1, 1, 1, -1, 1, -1, 1};
    std::vector<std::complex<double>> barker_complex;
    barker_complex.reserve(barker_real.size());

    for (int bit : barker_real)
    {
        barker_complex.emplace_back(bit * 1.1, bit * 1.1);
    }

    return barker_complex;
}

void fill_timestamp_words(int16_t *buffer)
{
    for (size_t index = 0; index < 2; ++index)
    {
        buffer[index] = static_cast<int16_t>(0xffff);
        buffer[10 + index] = static_cast<int16_t>(0xffff);
    }
}

void copy_complex_samples_to_tx_buffer(const std::vector<std::complex<double>> &samples, int16_t *buffer, int buffer_size, double scale)
{
    int sample_index = 0;
    for (int buffer_index = 13; buffer_index < 2 * buffer_size; buffer_index += 2)
    {
        if (sample_index < static_cast<int>(samples.size()))
        {
            const double limited_i = std::clamp(samples[static_cast<size_t>(sample_index)].real() * scale, -2047.0, 2047.0);
            const double limited_q = std::clamp(samples[static_cast<size_t>(sample_index)].imag() * scale, -2047.0, 2047.0);
            buffer[buffer_index] = static_cast<int16_t>(std::llround(limited_i)) << 4;
            buffer[buffer_index + 1] = static_cast<int16_t>(std::llround(limited_q)) << 4;
        }
        else
        {
            buffer[buffer_index] = 0;
            buffer[buffer_index + 1] = 0;
        }
        ++sample_index;
    }
}

void apply_runtime_sdr_updates(sdr_global_t *sdr,
                               double &prev_rx_sample_rate,
                               double &prev_tx_sample_rate,
                               double &prev_rx_freq,
                               double &prev_tx_freq,
                               double &prev_rx_gain,
                               double &prev_tx_gain)
{
    if (sdr->sdr == nullptr)
    {
        return;
    }

    if (sdr->sdr_config.rx_sample_rate != prev_rx_sample_rate)
    {
        prev_rx_sample_rate = sdr->sdr_config.rx_sample_rate;
        if (SoapySDRDevice_setSampleRate(sdr->sdr, SOAPY_SDR_RX, 0, sdr->sdr_config.rx_sample_rate) != 0)
        {
            printf("setSampleRate rx fail: %s\n", SoapySDRDevice_lastError());
        }
    }

    if (sdr->sdr_config.tx_sample_rate != prev_tx_sample_rate)
    {
        prev_tx_sample_rate = sdr->sdr_config.tx_sample_rate;
        if (SoapySDRDevice_setSampleRate(sdr->sdr, SOAPY_SDR_TX, 0, sdr->sdr_config.tx_sample_rate) != 0)
        {
            printf("setSampleRate tx fail: %s\n", SoapySDRDevice_lastError());
        }
    }

    if (sdr->sdr_config.rx_carrier_freq != prev_rx_freq)
    {
        prev_rx_freq = sdr->sdr_config.rx_carrier_freq;
        if (SoapySDRDevice_setFrequency(sdr->sdr, SOAPY_SDR_RX, 0, sdr->sdr_config.rx_carrier_freq, NULL) != 0)
        {
            printf("setFrequency rx fail: %s\n", SoapySDRDevice_lastError());
        }
    }

    if (sdr->sdr_config.tx_carrier_freq != prev_tx_freq)
    {
        prev_tx_freq = sdr->sdr_config.tx_carrier_freq;
        if (SoapySDRDevice_setFrequency(sdr->sdr, SOAPY_SDR_TX, 0, sdr->sdr_config.tx_carrier_freq, NULL) != 0)
        {
            printf("setFrequency tx fail: %s\n", SoapySDRDevice_lastError());
        }
    }

    if (sdr->sdr_config.rx_gain != prev_rx_gain)
    {
        prev_rx_gain = sdr->sdr_config.rx_gain;
        if (SoapySDRDevice_setGain(sdr->sdr, SOAPY_SDR_RX, *sdr->sdr_config.channels, sdr->sdr_config.rx_gain) != 0)
        {
            printf("setGain rx fail: %s\n", SoapySDRDevice_lastError());
        }
    }

    if (sdr->sdr_config.tx_gain != prev_tx_gain)
    {
        prev_tx_gain = sdr->sdr_config.tx_gain;
        if (SoapySDRDevice_setGain(sdr->sdr, SOAPY_SDR_TX, *sdr->sdr_config.channels, sdr->sdr_config.tx_gain) != 0)
        {
            printf("setGain tx fail: %s\n", SoapySDRDevice_lastError());
        }
    }
}

void update_runtime_rx_processing(sdr_global_t *sdr)
{
    const int sample_rate = static_cast<int>(sdr->sdr_config.rx_sample_rate);
    if (sample_rate <= 0 || sdr->phy.raw_samples.empty())
    {
        return;
    }

    const int syms = 5;
    const double beta = 0.75;
    const std::vector<double> matched_filter = srrc(syms, beta, sdr->phy.Nsps, 0.0);

    sdr->phy.matched_samples = convolve(sdr->phy.raw_samples, const_cast<std::vector<double> &>(matched_filter));
    sdr->phy.estimated_cfo_hz = coarse_max_freq_calculation(sdr->phy.matched_samples,
                                                            static_cast<int>(sdr->phy.matched_samples.size()),
                                                            sample_rate);
    sdr->phy.cfo_corrected_samples = coarse_freq_sync(sdr->phy.matched_samples,
                                                      sdr->phy.estimated_cfo_hz,
                                                      static_cast<int>(sdr->phy.matched_samples.size()),
                                                      sample_rate);
    sdr->phy.symb_sync_samples = clock_recovery_mueller_muller(sdr->phy.cfo_corrected_samples, sdr->phy.Nsps);
    sdr->phy.costas_sync_samples = costas_loop_bpsk(sdr->phy.symb_sync_samples);
    sdr->phy.spectrum_db = compute_power_spectrum_db(sdr->phy.raw_samples,
                                                     sdr->sdr_config.rx_sample_rate,
                                                     sdr->phy.spectrum_freq_hz);
}
}

struct SoapySDRDevice *setup_pluto_sdr(sdr_config_t *config)
{
    // Создание сущности устройства
    // args can be user defined or from the enumeration result
    SoapySDRKwargs args = {};
    char buffer_size[10]; // Allocate enough space
    sprintf(buffer_size, "%d", config->buffer_size);
    SoapySDRKwargs_set(&args, "driver", "plutosdr");
    if (1) {
        SoapySDRKwargs_set(&args, "uri", config->name);
    } else {
        SoapySDRKwargs_set(&args, "uri", "ip:192.168.2.1");
    }
    SoapySDRKwargs_set(&args, "direct", "1");
    SoapySDRKwargs_set(&args, "timestamp_every", buffer_size);
    SoapySDRKwargs_set(&args, "loopback", "0");
    SoapySDRDevice *sdr = SoapySDRDevice_make(&args);
    SoapySDRKwargs_clear(&args);

    if (sdr == NULL)
    {
        printf("SoapySDRDevice_make fail: %s\n", SoapySDRDevice_lastError());
        return NULL;
    }

    // Настраиваем устройства RX\TX
    if (SoapySDRDevice_setBandwidth(sdr, SOAPY_SDR_RX, 0, config->rx_bandwidth) != 0)
    {
        printf("setSampleRate rx fail: %s\n", SoapySDRDevice_lastError());
    }
    if (SoapySDRDevice_setSampleRate(sdr, SOAPY_SDR_RX, 0, config->rx_sample_rate) != 0)
    {
        printf("setSampleRate rx fail: %s\n", SoapySDRDevice_lastError());
    }
    if (SoapySDRDevice_setFrequency(sdr, SOAPY_SDR_RX, 0, config->rx_carrier_freq, NULL) != 0)
    {
        printf("setFrequency rx fail: %s\n", SoapySDRDevice_lastError());
    }
    if (SoapySDRDevice_setBandwidth(sdr, SOAPY_SDR_TX, 0, config->tx_bandwidth) != 0)
    {
        printf("setSampleRate rx fail: %s\n", SoapySDRDevice_lastError());
    }
    if (SoapySDRDevice_setSampleRate(sdr, SOAPY_SDR_TX, 0, config->tx_sample_rate) != 0)
    {
        printf("setSampleRate tx fail: %s\n", SoapySDRDevice_lastError());
    }
    if (SoapySDRDevice_setFrequency(sdr, SOAPY_SDR_TX, 0, config->tx_carrier_freq, NULL) != 0)
    {
        printf("setFrequency tx fail: %s\n", SoapySDRDevice_lastError());
    }
    printf("SoapySDRDevice_getFrequency tx: %lf\n", SoapySDRDevice_getFrequency(sdr, SOAPY_SDR_TX, 0));

    return sdr;
}

struct SoapySDRStream *setup_stream(struct SoapySDRDevice *sdr, sdr_config_t *config, bool isRx)
{
    if(sdr){
        size_t channel_count = sizeof(config->channels) / sizeof(config->channels[0]);
        SoapySDRStream *stream;

        if(isRx){
            stream = SoapySDRDevice_setupStream(sdr, SOAPY_SDR_RX, SOAPY_SDR_CS16, config->channels, channel_count, NULL);
            if (stream == NULL)
            {
                printf("setupStream rx fail: %s\n", SoapySDRDevice_lastError());
                return NULL;
            }
            if(SoapySDRDevice_setGain(sdr, SOAPY_SDR_RX, *config->channels, config->rx_gain) !=0 ){
                printf("setGain rx fail: %s\n", SoapySDRDevice_lastError());
            }
            
            // Получение MTU (Maximum Transmission Unit), в нашем случае - размер буферов. 
            size_t rx_mtu = SoapySDRDevice_getStreamMTU(sdr, stream);
            printf("MTU - RX: %lu\n",rx_mtu);

            //activate streams
            SoapySDRDevice_activateStream(sdr, stream, 0, 0, 0); //start streaming
            
            printf("Streams are activated\n");
        } else {
            stream = SoapySDRDevice_setupStream(sdr, SOAPY_SDR_TX, SOAPY_SDR_CS16, config->channels, channel_count, NULL);
            if (stream == NULL)
            {
                printf("setupStream tx fail: %s\n", SoapySDRDevice_lastError());
                return NULL;
            }
            if(SoapySDRDevice_setGain(sdr, SOAPY_SDR_TX, *config->channels, config->tx_gain) !=0 ){
                printf("setGain tx fail: %s\n", SoapySDRDevice_lastError());
            }
            size_t tx_mtu = SoapySDRDevice_getStreamMTU(sdr, stream);
            printf("MTU - TX: %lu\n", tx_mtu);

            SoapySDRDevice_activateStream(sdr, stream, 0, 0, 0); //start streaming
        }
        return stream;
    } else {
        return NULL;
    }
}

void fill_test_tx_buffer(int16_t *buffer, int size)
{
    int Nsps = 10;
    std::vector<int> bit_array = generate_bit_array(size/Nsps*2);
    std::vector<std::complex<double>> modulated_array = modulate(bit_array, 2);
    std::vector<std::complex<double>> upsampled_bit_array = upsample(modulated_array, Nsps);
    std::vector<std::complex<double>> pulse_shaped = pulse_shaping(upsampled_bit_array, 0, Nsps);
    std::cout << "bit_array size = " << bit_array.size() << std::endl;
    std::cout << "modulated_array size = " << modulated_array.size() << std::endl;
    std::cout << "upsampled_bit_array size = " << upsampled_bit_array.size() << std::endl;
    std::cout << "pulse_shaped size = " << pulse_shaped.size() << std::endl;
    // заполнение tx_buff значениями сэмплов первые 16 бит - I, вторые 16 бит - Q.
    // for (int i = 0; i < pulse_shaped.size(); i++)
    // {
    //     std::cout << pulse_shaped[i] << " ";
    // }
    // std::cout << std::endl;
    for (int i = 0; i < 2 * size; i+=2)
    {
        buffer[i] = int(pulse_shaped[i].real() * 2000) << 4;
        buffer[i + 1] = int(pulse_shaped[i].imag() * 2000) << 4;
        //std::cout << buffer[i] << " " << buffer[i+1] << " ";
    }
    std::cout << std::endl;

    //prepare fixed bytes in transmit buffer
    //we transmit a pattern of FFFF FFFF [TS_0]00 [TS_1]00 [TS_2]00 [TS_3]00 [TS_4]00 [TS_5]00 [TS_6]00 [TS_7]00 FFFF FFFF
    //that is a flag (FFFF FFFF) followed by the 64 bit timestamp, split into 8 bytes and packed into the lsb of each of the DAC words.
    //DAC samples are left aligned 12-bits, so each byte is left shifted into place
    for(size_t i = 0; i < 2; i++)
    {
        buffer[0 + i] = 0xffff;
        // 8 x timestamp words
        buffer[10 + i] = 0xffff;
    }
}

void run_sdr(sdr_global_t *sdr)
{
    if (sdr->sdr)
    {
        const long  timeoutUs = 400000; // arbitrarily chosen (взяли из srsRAN)
        double prev_rx_sample_rate = sdr->sdr_config.rx_sample_rate;
        double prev_tx_sample_rate = sdr->sdr_config.tx_sample_rate;
        double prev_rx_freq = sdr->sdr_config.rx_carrier_freq;
        double prev_tx_freq = sdr->sdr_config.tx_carrier_freq;
        double prev_rx_gain = sdr->sdr_config.rx_gain;
        double prev_tx_gain = sdr->sdr_config.tx_gain;
            
        // Начинается работа с получением и отправкой сэмплов
        int buffers_read = 0;
        while (sdr->running)
        {
            apply_runtime_sdr_updates(sdr,
                                      prev_rx_sample_rate,
                                      prev_tx_sample_rate,
                                      prev_rx_freq,
                                      prev_tx_freq,
                                      prev_rx_gain,
                                      prev_tx_gain);

            void *rx_buffs[] = {sdr->phy.pluto_rx_buffer};
            int flags;        // flags set by receive operation
            long long timeNs; //timestamp for receive buffer

            int sr = SoapySDRDevice_readStream(sdr->sdr, sdr->rxStream, rx_buffs, sdr->sdr_config.buffer_size, &flags, &timeNs, timeoutUs);
            if (sr < 0)
            {
                printf("ERROR. SoapySDRDevice_readStream.\n");
                continue;
            }
            if(!sdr->sdr_config.is_tx){
                for (int i = 0; i < sdr->sdr_config.buffer_size; i++){
                    sdr->phy.raw_samples[i] = std::complex<double>(sdr->phy.pluto_rx_buffer[i * 2], sdr->phy.pluto_rx_buffer[i * 2 + 1] );
                }
                update_runtime_rx_processing(sdr);
            }
            sdr->phy.rx_timeNs = timeNs;

            // Переменная для времени отправки сэмплов относительно текущего приема
            long long tx_time = timeNs + (4 * 1000 * 1000); // на 4 [мс] в будущее


            void *tx_buffs[] = {sdr->phy.pluto_tx_buffer};
            // Добавляем время, когда нужно передать блок tx_buffer, через N -наносекунд
            for(size_t i = 0; i < 8; i++)
            {
                // Extract byte from tx time
                uint8_t tx_time_byte = (tx_time >> (i * 8)) & 0xff;

                // Add byte to buffer
                sdr->phy.pluto_tx_buffer[2 + i] = tx_time_byte << 4;
            }
            if(sdr->sdr_config.is_tx == true){
                if( (buffers_read % 2 == 0) ){
                    //printf("Buffer: %lu - Samples: %i, Flags: %i, Time: %lli, TimeDiff: %lli\n", 0, sr, flags, timeNs, timeNs - last_time);
                    flags = SOAPY_SDR_HAS_TIME;
                    int st = SoapySDRDevice_writeStream(sdr->sdr, sdr->txStream, (const void * const*)tx_buffs, sdr->sdr_config.buffer_size, &flags, tx_time, timeoutUs);
                    if (st != sdr->sdr_config.buffer_size)
                    {
                        printf("TX Failed: %i\n", st);
                    }
                }
                buffers_read++;
            }
        }
        close_pluto_sdr(sdr);
    }
}

void prepare_test_tx_buffer(sdr_global_t *sdr)
{
    sdr->test_rx_sdr.samples_to_tx.clear();
    sdr->test_rx_sdr.pulse_shaped.clear();

    if (sdr->ofdm_config.enabled)
    {
        run_reference_ofdm_test(sdr);
        copy_complex_samples_to_tx_buffer(sdr->ofdm_test.tx_time_samples,
                                          sdr->phy.pluto_tx_buffer,
                                          sdr->sdr_config.buffer_size,
                                          2000.0);
        fill_timestamp_words(sdr->phy.pluto_tx_buffer);
        return;
    }

    // 1. Код Баркера
    std::cout << "Формируем код Баркера (13 бит)" << std::endl;
    const std::vector<std::complex<double>> barker_complex = build_barker13_sequence();

    // 2. "0X00Hello from user10" в ASCII\UTF-8 - 104 бита
    std::vector<int> hello_sibguti = build_hello_sibguti_bits();

    std::cout << "text len = " << hello_sibguti.size() << std::endl;

    // 3. Модуляция 4_2_QAM
    // std::vector<int> pam_4_data;
    // pam_4(hello_sibguti, pam_4_data);
    // std::cout << "pam_4_data = " << pam_4_data.size() << std::endl;

    // std::vector<std::complex<double>> modulated_data;
    // pam_4_to_qam_4_2(pam_4_data, modulated_data);
    // 3. Модуляция QPSK
    std::vector<std::complex<double>> modulated_data = modulate(hello_sibguti, 1);

    // 4. Объединяем Код Баркера с текстом (после модуляции)
    std::vector<std::complex<double>> frame_data;
    frame_data.reserve(barker_complex.size() + modulated_data.size());
    frame_data.insert(frame_data.end(), barker_complex.begin(), barker_complex.end());
    frame_data.insert(frame_data.end(), modulated_data.begin(), modulated_data.end());
    
    std::vector<std::complex<double>> summ_vector;
    for (int i = 0; i < 1; i++)
    {
        summ_vector.insert(summ_vector.end(), frame_data.begin(), frame_data.end());
    }
    // std::cout << "frame_data = " << summ_vector.size() << std::endl;
    // for (int i = 0; i < frame_data.size();i++){
    //     std::cout << frame_data[i] << " ";
    // }
    // std::cout << std::endl;
    std::cout << "summ_vector len = " << summ_vector.size() << std::endl;
    // 5. Апсемплинг и Формирующий фильтр
    int nsps = sdr->phy.Nsps;
    int syms = 5;
    double beta = 0.75;
    std::vector<std::complex<double>> upsampled = upsample(summ_vector, nsps);
    std::vector<double> filter = srrc(syms, beta, nsps, 0.0f);
    sdr->test_rx_sdr.pulse_shaped = convolve(upsampled, filter);
    for (int i = 0; i < static_cast<int>(sdr->test_rx_sdr.pulse_shaped.size()); i++)
    {
        sdr->test_rx_sdr.samples_to_tx.push_back({  int(sdr->test_rx_sdr.pulse_shaped[i].real() * 2000) << 4, 
                                                    int(sdr->test_rx_sdr.pulse_shaped[i].imag() * 2000) << 4});
    }
    std::cout << "pulse size = " << sdr->test_rx_sdr.pulse_shaped.size() << std::endl;

    copy_complex_samples_to_tx_buffer(sdr->test_rx_sdr.pulse_shaped,
                                      sdr->phy.pluto_tx_buffer,
                                      sdr->sdr_config.buffer_size,
                                      2000.0);
    fill_timestamp_words(sdr->phy.pluto_tx_buffer);
}

void test_rx_bpsk_barker13(sdr_global_t *sdr)
{
    sdr->test_bpsk_barker13 = test_set_t{};
    sdr->test_bpsk_barker13.bit_array = build_hello_sibguti_bits();
    int buffer_size = sdr->sdr_config.buffer_size;
    int sample_rate = sdr->sdr_config.rx_sample_rate;
    int nsps = sdr->phy.Nsps;
    
    // 1. Кладем сэмплы в буффер (по размеру буфера)
    int target_idx = 8200;
    for (int i = target_idx; i < target_idx + buffer_size; i++){
        sdr->test_bpsk_barker13.channel_samples.push_back(test_rx_samples_bpsk_barker13[i] / std::pow(2, 11));
    }

    // 2. Согласованный фильтр (SRRC)
    int syms = 5;
    double beta = 0.75;
    std::vector<double> filter = srrc(syms, beta, nsps, 0.0f);
    sdr->test_bpsk_barker13.matched_samples = convolve(sdr->test_bpsk_barker13.channel_samples, filter);

    sdr->test_bpsk_barker13.estimated_cfo_hz = coarse_max_freq_calculation(sdr->test_bpsk_barker13.matched_samples,
                                                                            static_cast<int>(sdr->test_bpsk_barker13.matched_samples.size()),
                                                                            sample_rate);
    sdr->test_bpsk_barker13.cfo_corrected_samples = coarse_freq_sync(sdr->test_bpsk_barker13.matched_samples,
                                                                     sdr->test_bpsk_barker13.estimated_cfo_hz,
                                                                     static_cast<int>(sdr->test_bpsk_barker13.matched_samples.size()),
                                                                     sample_rate);

    // 3. Символьная синхронизация \ downsampling
    sdr->test_bpsk_barker13.ted_samples = clock_recovery_mueller_muller(sdr->test_bpsk_barker13.cfo_corrected_samples, nsps);

    // 4. Частотная синхронизация (Costas Loop)
    sdr->test_bpsk_barker13.costas_samples = costas_loop_bpsk(sdr->test_bpsk_barker13.ted_samples);
    
    // 4.5 Нормируем к единице
    double max = 0.0f;
    sdr->test_bpsk_barker13.quantalph.resize(sdr->test_bpsk_barker13.costas_samples.size());
    for (int i = 0; i < sdr->test_bpsk_barker13.costas_samples.size(); i++) {
        if(sdr->test_bpsk_barker13.costas_samples[i].real() > max){
            max = sdr->test_bpsk_barker13.costas_samples[i].real();
        }
    }
    for (int i = 0; i < sdr->test_bpsk_barker13.costas_samples.size(); i++) {
        sdr->test_bpsk_barker13.quantalph[i] = sdr->test_bpsk_barker13.costas_samples[i] / max;
    }
    // 5. Корреляция по Баркеру
    const std::vector<std::complex<double>> barker_complex = build_barker13_sequence();
    sdr->test_bpsk_barker13.barker_correlation = correlate(sdr->test_bpsk_barker13.quantalph, barker_complex);
    int barker_index = 0;
    double max_threashold = 8;
    for (int i = 0; i < sdr->test_bpsk_barker13.barker_correlation.size(); i++)
    {
        if( sdr->test_bpsk_barker13.barker_correlation[i].real() >= max_threashold || 
            sdr->test_bpsk_barker13.barker_correlation[i].imag() >= max_threashold)
        {
            barker_index = i;
            std::cout << "Barker found in " << barker_index << std::endl;
        }
    }
    
    int val = 0;
    int compare = 0;

    for (int i = barker_index + 13; i < barker_index + 13 + 176; i++)
    {
        compare = i - (barker_index + 13);
        if (sdr->test_bpsk_barker13.quantalph[i].real() > 0)
        {
            val = 1;
        }
        else {
            val = 0;
        }
        sdr->test_bpsk_barker13.demod_bit_array.push_back(val);
        
        if(compare % 8 == 0){
            std::cout << " ";
        }
        std::cout << val;
    }

    std::cout << std::endl;

    std::cout << "Transmitted Bit array size = " << sdr->test_bpsk_barker13.bit_array.size() << std::endl;
    std::cout << "Received Bit array size = " << sdr->test_bpsk_barker13.demod_bit_array.size() << std::endl;
    int success_counter = 0;
    for (int i = 0; i < static_cast<int>(sdr->test_bpsk_barker13.bit_array.size()); i++)
    {
        if(sdr->test_bpsk_barker13.bit_array[i] == sdr->test_bpsk_barker13.demod_bit_array[i]){
            success_counter++;
        }
    }
    std::cout << "Estimated CFO = " << sdr->test_bpsk_barker13.estimated_cfo_hz << " Hz" << std::endl;
    std::cout << "Success rate = " << (100.0 * success_counter / sdr->test_bpsk_barker13.demod_bit_array.size()) << "%" <<std::endl;
}

void run_reference_ofdm_test(sdr_global_t *sdr)
{
    sdr->ofdm_test = ofdm_test_state_t{};
    sdr->ofdm_test.tx_bits = build_hello_sibguti_bits();
    sdr->ofdm_test.injected_cfo_hz = 1500.0;

    const std::complex<double> pilot_value(sdr->ofdm_config.pilot_real, sdr->ofdm_config.pilot_imag);
    const double sample_rate = sdr->sdr_config.rx_sample_rate > 0.0 ? sdr->sdr_config.rx_sample_rate : 4.0e6;
    const int fft_size = sdr->ofdm_config.fft_size;
    const int cp_size = sdr->ofdm_config.cp_size;
    const int zero_prefix = cp_size + 8;

    sdr->ofdm_test.grid = create_ofdm_grid(fft_size, sdr->ofdm_config.pilots_count, sdr->ofdm_config.guard_size);
    sdr->ofdm_test.tx_symbols = modulate(sdr->ofdm_test.tx_bits, 1);
    sdr->ofdm_test.tx_frequency_symbols = map_symbols_to_ofdm_grid(sdr->ofdm_test.tx_symbols,
                                                                   sdr->ofdm_test.grid,
                                                                   pilot_value);
    sdr->ofdm_test.tx_time_samples = batch_ifft_1d(sdr->ofdm_test.tx_frequency_symbols, fft_size);
    sdr->ofdm_test.tx_time_samples = add_cyclic_prefix(sdr->ofdm_test.tx_time_samples, fft_size, cp_size);

    sdr->ofdm_test.rx_samples.assign(static_cast<size_t>(zero_prefix), std::complex<double>(0.0, 0.0));
    const std::vector<std::complex<double>> shifted_samples = apply_frequency_offset(sdr->ofdm_test.tx_time_samples,
                                                                                     sdr->ofdm_test.injected_cfo_hz,
                                                                                     sample_rate);
    sdr->ofdm_test.rx_samples.insert(sdr->ofdm_test.rx_samples.end(), shifted_samples.begin(), shifted_samples.end());
    sdr->ofdm_test.rx_samples.insert(sdr->ofdm_test.rx_samples.end(),
                                     static_cast<size_t>(zero_prefix),
                                     std::complex<double>(0.0, 0.0));

    const int expected_symbol_count = static_cast<int>(sdr->ofdm_test.tx_frequency_symbols.size() / static_cast<size_t>(fft_size));
    sdr->ofdm_test.cp_metric = cyclic_prefix_correlation(sdr->ofdm_test.rx_samples, fft_size, cp_size);
    sdr->ofdm_test.symbol_starts = detect_ofdm_symbol_starts(sdr->ofdm_test.cp_metric,
                                                             fft_size,
                                                             cp_size,
                                                             expected_symbol_count);

    if (static_cast<int>(sdr->ofdm_test.symbol_starts.size()) != expected_symbol_count)
    {
        sdr->ofdm_test.symbol_starts.clear();
        for (int symbol_index = 0; symbol_index < expected_symbol_count; ++symbol_index)
        {
            sdr->ofdm_test.symbol_starts.push_back(zero_prefix + symbol_index * (fft_size + cp_size));
        }
    }

    sdr->ofdm_test.estimated_cfo_hz = estimate_cfo_from_cp(sdr->ofdm_test.rx_samples,
                                                            sdr->ofdm_test.symbol_starts,
                                                            fft_size,
                                                            cp_size,
                                                            sample_rate);
    sdr->ofdm_test.cfo_corrected_samples = apply_frequency_offset(sdr->ofdm_test.rx_samples,
                                                                  -sdr->ofdm_test.estimated_cfo_hz,
                                                                  sample_rate);
    sdr->ofdm_test.rx_no_cp_samples = remove_cyclic_prefix(sdr->ofdm_test.cfo_corrected_samples,
                                                           sdr->ofdm_test.symbol_starts,
                                                           fft_size,
                                                           cp_size);
    sdr->ofdm_test.rx_frequency_symbols = batch_fft_1d(sdr->ofdm_test.rx_no_cp_samples, fft_size);
    sdr->ofdm_test.rx_data_symbols = extract_ofdm_data_symbols(sdr->ofdm_test.rx_frequency_symbols,
                                                               sdr->ofdm_test.grid);
    sdr->ofdm_test.rx_bits = demodulate(sdr->ofdm_test.rx_data_symbols, 1);

    if (sdr->ofdm_test.rx_bits.size() > sdr->ofdm_test.tx_bits.size())
    {
        sdr->ofdm_test.rx_bits.resize(sdr->ofdm_test.tx_bits.size());
    }

    for (size_t index = 0; index < sdr->ofdm_test.rx_bits.size() && index < sdr->ofdm_test.tx_bits.size(); ++index)
    {
        if (sdr->ofdm_test.rx_bits[index] == sdr->ofdm_test.tx_bits[index])
        {
            ++sdr->ofdm_test.matched_bits;
        }
    }

    sdr->ofdm_test.spectrum_db = compute_power_spectrum_db(sdr->ofdm_test.cfo_corrected_samples,
                                                           sample_rate,
                                                           sdr->ofdm_test.spectrum_freq_hz);
}

void calculate_test_set(sdr_global_t *sdr)
{
    sdr->test_set.N = sdr->test_set.Nbit / sdr->test_set.MO;
    std::cout << "sdr->test_set.N = " << sdr->test_set.N << std::endl;
    sdr->test_set.xAxis.resize(sdr->test_set.N);
    sdr->test_set.xAxis_upsampled.resize(sdr->test_set.N * sdr->test_set.symb_size); 
    std::iota(sdr->test_set.xAxis.begin(), sdr->test_set.xAxis.end(), 0);
    std::iota(sdr->test_set.xAxis_upsampled.begin(), sdr->test_set.xAxis_upsampled.end(), 0);
    // 2. Модуляция\манипуляция BPSK\QPSK\N_QAM и др
    sdr->test_set.modulated_array = modulate(sdr->test_set.bit_array, sdr->test_set.MO);
    for (int i = 0; i < (int)sdr->test_set.modulated_array.size(); i++){
        std::cout << sdr->test_set.modulated_array[i];
    }
    std::cout << std::endl;

    // 3. Формирование Символов (upsampling)
    sdr->test_set.upsampled_bit_array = upsample(sdr->test_set.modulated_array, sdr->test_set.symb_size);

    // 4. Pulse shaping (формирующий фильтр matched filter)
    sdr->test_set.pulse_shaped = pulse_shaping(sdr->test_set.upsampled_bit_array, 0, sdr->test_set.symb_size);
    for (int i = 0; i < (int)sdr->test_set.pulse_shaped.size(); i++){
        std::cout << sdr->test_set.pulse_shaped[i] << " "; 
    }
    std::cout << "" << std::endl;

    // 5. Channel
    // sdr->test_set.channel_samples;

    // 5. Matched filter
    std::cout << "5. Matched filter" << std::endl;
    sdr->test_set.matched_samples = pulse_shaping(sdr->test_set.pulse_shaped, 0, sdr->test_set.symb_size);
    for (int i = 0; i < (int)sdr->test_set.matched_samples.size(); i++){
        std::cout << sdr->test_set.matched_samples[i] << " "; 
    }
    std::cout << "" << std::endl;

    std::cout << "6. TED" << std::endl;
    // sdr->test_set.ted_err_idx = ted(sdr->test_set.matched_samples, sdr->test_set.symb_size);
    sdr->test_set.ted_samples = symbol_sync(sdr->test_set.matched_samples, sdr->test_set.symb_size);
    sdr->test_set.ted_indexes.resize(sdr->test_set.N * sdr->test_set.symb_size);
    for (int i = 0; i < (int)sdr->test_set.ted_err_idx.size(); i++){
        sdr->test_set.ted_indexes[sdr->test_set.ted_err_idx[i]] = 10;
        std::cout << sdr->test_set.ted_err_idx[i] << " ";
    }
    std::cout << "" << std::endl;
    for (int i = 0; i < (int)sdr->test_set.ted_samples.size(); i++){
        std::cout << sdr->test_set.ted_samples[i] << " ";
    }
    std::cout << "" << std::endl;

    std::cout << "6. Costas Loop" << std::endl;
    sdr->test_set.costas_samples = costas_loop(sdr->test_set.ted_samples);
    for (int i = 0; i < (int)sdr->test_set.costas_samples.size(); i++){
        std::cout << sdr->test_set.costas_samples[i] << " ";
    }
    std::cout << "" << std::endl;
}

void close_pluto_sdr(sdr_global_t *sdr)
{
    printf("Trying to close Pluto SDR\n");
    if (sdr == nullptr)
    {
        return;
    }

    if (sdr->sdr != nullptr && sdr->rxStream != nullptr)
    {
        SoapySDRDevice_deactivateStream(sdr->sdr, sdr->rxStream, 0, 0);
        SoapySDRDevice_closeStream(sdr->sdr, sdr->rxStream);
        sdr->rxStream = nullptr;
    }

    if (sdr->sdr != nullptr && sdr->txStream != nullptr)
    {
        SoapySDRDevice_deactivateStream(sdr->sdr, sdr->txStream, 0, 0);
        SoapySDRDevice_closeStream(sdr->sdr, sdr->txStream);
        sdr->txStream = nullptr;
    }

    if (sdr->sdr != nullptr)
    {
        SoapySDRDevice_unmake(sdr->sdr);
        sdr->sdr = nullptr;
    }

    printf("Pluto SDR is closed. Streams are deactivated.\n");
}
