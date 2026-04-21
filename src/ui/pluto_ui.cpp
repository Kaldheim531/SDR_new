#include <vector>
#include <iostream>
#include <numeric>

#include <GL/glew.h>
#include <SDL2/SDL.h>
#include "backends/imgui_impl_opengl3.h"
#include "backends/imgui_impl_sdl2.h"
#include "imgui.h"
#include "implot.h"
#include "imgui_internal.h"

#include "bit_generation.h"
#include "pulse_shaping.h"
#include "modulation.h"
#include "math_operations.h"
#include "pluto_sdr_lib.h"
#include "pluto_ui.h"
#include "test_rx_samples_pam_qam4_2_barker13.h"
#include "test_rx_samples_bpsk_barker13.h"


void test_header(const char* label, void(*demo)(sdr_global_t *, test_set_t &),sdr_global_t *sdr, test_set_t &test_set) {
    if (ImGui::TreeNodeEx(label)) {
        demo(sdr, test_set);
        ImGui::TreePop();
    }
}

namespace
{
void plot_complex_constellation(const char *title, const std::vector<std::complex<double>> &samples, double axis_limit)
{
    if (samples.empty())
    {
        return;
    }

    if (ImPlot::BeginPlot(title))
    {
        ImPlot::SetupAxes("I", "Q");
        ImPlot::SetupAxisLimits(ImAxis_X1, -axis_limit, axis_limit, ImGuiCond_Always);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -axis_limit, axis_limit, ImGuiCond_Always);
        ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, 1.8);
        ImPlot::PlotScatterG(
            "Signal",
            [](int idx, void *data) {
                const auto &vec = *static_cast<const std::vector<std::complex<double>> *>(data);
                return ImPlotPoint(vec[static_cast<size_t>(idx)].real(), vec[static_cast<size_t>(idx)].imag());
            },
            const_cast<std::vector<std::complex<double>> *>(&samples),
            static_cast<int>(samples.size()));
        ImPlot::EndPlot();
    }
}

void plot_complex_components(const char *title, const std::vector<std::complex<double>> &samples)
{
    if (samples.empty())
    {
        return;
    }

    if (ImPlot::BeginPlot(title))
    {
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::PlotLineG(
            "I",
            [](int idx, void *data) {
                const auto &vec = *static_cast<const std::vector<std::complex<double>> *>(data);
                return ImPlotPoint(idx, vec[static_cast<size_t>(idx)].real());
            },
            const_cast<std::vector<std::complex<double>> *>(&samples),
            static_cast<int>(samples.size()));
        ImPlot::PlotLineG(
            "Q",
            [](int idx, void *data) {
                const auto &vec = *static_cast<const std::vector<std::complex<double>> *>(data);
                return ImPlotPoint(idx, vec[static_cast<size_t>(idx)].imag());
            },
            const_cast<std::vector<std::complex<double>> *>(&samples),
            static_cast<int>(samples.size()));
        ImPlot::EndPlot();
    }
}

void plot_real_signal(const char *title, const std::vector<double> &samples)
{
    if (samples.empty())
    {
        return;
    }

    if (ImPlot::BeginPlot(title))
    {
        ImPlot::PlotLine(title, samples.data(), static_cast<int>(samples.size()));
        ImPlot::EndPlot();
    }
}

void plot_spectrum(const char *title, const std::vector<double> &frequency_hz, const std::vector<double> &spectrum_db)
{
    if (frequency_hz.empty() || spectrum_db.empty())
    {
        return;
    }

    const int point_count = std::min(frequency_hz.size(), spectrum_db.size());
    if (ImPlot::BeginPlot(title))
    {
        ImPlot::SetupAxes("Frequency, Hz", "Magnitude, dB");
        ImPlot::PlotLine("Spectrum", frequency_hz.data(), spectrum_db.data(), static_cast<int>(point_count));
        ImPlot::EndPlot();
    }
}

void show_ofdm_reference_tab(sdr_global_t *sdr)
{
    ImGui::Text("FFT = %d, CP = %d, Guard = %d, Pilots = %d",
                sdr->ofdm_config.fft_size,
                sdr->ofdm_config.cp_size,
                sdr->ofdm_config.guard_size,
                sdr->ofdm_config.pilots_count);
    ImGui::Text("Injected CFO = %.2f Hz", sdr->ofdm_test.injected_cfo_hz);
    ImGui::Text("Estimated CFO = %.2f Hz", sdr->ofdm_test.estimated_cfo_hz);
    ImGui::Text("Matched bits = %d / %zu", sdr->ofdm_test.matched_bits, sdr->ofdm_test.tx_bits.size());

    plot_spectrum("OFDM Spectrum", sdr->ofdm_test.spectrum_freq_hz, sdr->ofdm_test.spectrum_db);
    plot_real_signal("CP Correlation", sdr->ofdm_test.cp_metric);
    plot_complex_constellation("OFDM Constellation", sdr->ofdm_test.rx_data_symbols, 2.0);
    plot_complex_components("OFDM Time Samples", sdr->ofdm_test.tx_time_samples);

    ImGui::SeparatorText("Bits");
    ImGui::BeginChild("OFDM Bits", ImVec2(0.0f, 140.0f), true);
    ImGui::Text("TX:");
    for (size_t index = 0; index < sdr->ofdm_test.tx_bits.size(); ++index)
    {
        ImGui::Text("%d", sdr->ofdm_test.tx_bits[index]);
        ImGui::SameLine();
    }
    ImGui::NewLine();
    ImGui::Text("RX:");
    for (size_t index = 0; index < sdr->ofdm_test.rx_bits.size(); ++index)
    {
        ImGui::Text("%d", sdr->ofdm_test.rx_bits[index]);
        ImGui::SameLine();
    }
    ImGui::EndChild();
}
}


void run_gui(sdr_global_t *sdr)
{
    if(!sdr->sdr_config.is_tx){
        SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER);
        SDL_Window* window = SDL_CreateWindow(
            "Backend start", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
            1920, 1080, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
        SDL_GLContext gl_context = SDL_GL_CreateContext(window);

        ImGui::CreateContext();
        ImPlot::CreateContext();
        ImGuiIO& io = ImGui::GetIO(); (void)io;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // Включить Keyboard Controls
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // Включить Gamepad Controls
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;         // Включить Docking
        // io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;       // Включить Multi-Viewport / Platform Windows. Позволяет работать "окнам" вне основного окна. 

        ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
        ImGui_ImplOpenGL3_Init("#version 330");

        // auto last_frame_time = std::chrono::steady_clock::now();
        while (sdr->running) {

            // Обработка event'ов (inputs, window resize, mouse moving, etc.)
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                // std::cout << "Processing some event: "<< event.type << " timestamp: " << event.motion.timestamp << std::endl;
                ImGui_ImplSDL2_ProcessEvent(&event);
                if (event.type == SDL_QUIT) {
                    sdr->running = false;
                }
            }

            // Start the Dear ImGui frame
            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();
            ImGuiID dockspace_id = ImGui::GetID("My Dockspace");
            ImGuiViewport* viewport = ImGui::GetMainViewport();

            // Create settings
            if (ImGui::DockBuilderGetNode(dockspace_id) == nullptr)
            {
                ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_DockSpace);
                ImGui::DockBuilderSetNodeSize(dockspace_id, viewport->Size);
                ImGuiID dock_id_left = 0;
                ImGuiID dock_id_main = dockspace_id;
                ImGui::DockBuilderSplitNode(dock_id_main, ImGuiDir_Left, 0.20f, &dock_id_left, &dock_id_main);
                ImGuiID dock_id_left_top = 0;
                ImGuiID dock_id_left_bottom = 0;
                ImGui::DockBuilderSplitNode(dock_id_left, ImGuiDir_Up, 0.50f, &dock_id_left_top, &dock_id_left_bottom);
                ImGui::DockBuilderDockWindow("Main", dock_id_main);
                ImGui::DockBuilderDockWindow("Properties", dock_id_left_top);
                ImGui::DockBuilderDockWindow("Scene", dock_id_left_bottom);
                ImGui::DockBuilderFinish(dockspace_id);
            }
            ImGui::DockSpaceOverViewport(dockspace_id, viewport, ImGuiDockNodeFlags_PassthruCentralNode);

            show_global_menu_bar(sdr);
            show_properties_window(sdr);
            show_main_window(sdr);
            

            ImGui::Render();
            glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

            SDL_GL_SwapWindow(window);
        }

        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImPlot::DestroyContext();
        ImGui::DestroyContext();
        SDL_GL_DeleteContext(gl_context);
        SDL_DestroyWindow(window);
        SDL_Quit();
    }
}

void show_global_menu_bar(sdr_global_t *sdr)
{
    if(ImGui::BeginMainMenuBar()){
        if (ImGui::BeginMenu("File"))
        {
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }
}


void show_properties_window(sdr_global_t *sdr)
{
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    ImGui::Begin("Properties");
    ImGui::Text("URI: %s", sdr->sdr_config.name);

    bool rebuild_ofdm = false;
    bool rebuild_tx = false;

    float rx_carrier_mhz = static_cast<float>(sdr->sdr_config.rx_carrier_freq / 1.0e6);
    float tx_carrier_mhz = static_cast<float>(sdr->sdr_config.tx_carrier_freq / 1.0e6);
    float rx_gain = static_cast<float>(sdr->sdr_config.rx_gain);
    float tx_gain = static_cast<float>(sdr->sdr_config.tx_gain);
    float rx_sample_rate_mhz = static_cast<float>(sdr->sdr_config.rx_sample_rate / 1.0e6);
    float tx_sample_rate_mhz = static_cast<float>(sdr->sdr_config.tx_sample_rate / 1.0e6);
    float pilot_real = static_cast<float>(sdr->ofdm_config.pilot_real);
    float pilot_imag = static_cast<float>(sdr->ofdm_config.pilot_imag);

    ImGui::SeparatorText("SDR");
    if (ImGui::SliderFloat("Rx carrier, MHz", &rx_carrier_mhz, 1.0f, 6000.0f, "%.3f"))
    {
        sdr->sdr_config.rx_carrier_freq = rx_carrier_mhz * 1.0e6;
    }
    if (ImGui::SliderFloat("Tx carrier, MHz", &tx_carrier_mhz, 1.0f, 6000.0f, "%.3f"))
    {
        sdr->sdr_config.tx_carrier_freq = tx_carrier_mhz * 1.0e6;
    }
    if (ImGui::SliderFloat("Rx gain, dB", &rx_gain, 0.0f, 70.0f, "%.2f"))
    {
        sdr->sdr_config.rx_gain = rx_gain;
    }
    if (ImGui::SliderFloat("Tx gain, dB", &tx_gain, -89.0f, 0.0f, "%.2f"))
    {
        sdr->sdr_config.tx_gain = tx_gain;
    }
    if (ImGui::SliderFloat("Rx sample rate, MHz", &rx_sample_rate_mhz, 0.2f, 10.0f, "%.3f"))
    {
        sdr->sdr_config.rx_sample_rate = rx_sample_rate_mhz * 1.0e6;
        rebuild_ofdm = true;
    }
    if (ImGui::SliderFloat("Tx sample rate, MHz", &tx_sample_rate_mhz, 0.2f, 10.0f, "%.3f"))
    {
        sdr->sdr_config.tx_sample_rate = tx_sample_rate_mhz * 1.0e6;
    }

    ImGui::SeparatorText("OFDM");
    bool ofdm_enabled = sdr->ofdm_config.enabled;
    if (ImGui::Checkbox("Transmit OFDM", &ofdm_enabled))
    {
        sdr->ofdm_config.enabled = ofdm_enabled;
        rebuild_ofdm = true;
        rebuild_tx = true;
    }
    rebuild_ofdm |= ImGui::SliderInt("FFT size", &sdr->ofdm_config.fft_size, 32, 256);
    rebuild_ofdm |= ImGui::SliderInt("CP size", &sdr->ofdm_config.cp_size, 4, 64);
    rebuild_ofdm |= ImGui::SliderInt("Guard size", &sdr->ofdm_config.guard_size, 2, 16);
    rebuild_ofdm |= ImGui::SliderInt("Pilots count", &sdr->ofdm_config.pilots_count, 1, 16);
    if (ImGui::SliderFloat("Pilot I", &pilot_real, -2.0f, 2.0f, "%.2f"))
    {
        sdr->ofdm_config.pilot_real = pilot_real;
        rebuild_ofdm = true;
    }
    if (ImGui::SliderFloat("Pilot Q", &pilot_imag, -2.0f, 2.0f, "%.2f"))
    {
        sdr->ofdm_config.pilot_imag = pilot_imag;
        rebuild_ofdm = true;
    }
    if (ImGui::Button("Rebuild OFDM"))
    {
        rebuild_ofdm = true;
        rebuild_tx = true;
    }

    if (rebuild_ofdm && sdr->ofdm_config.enabled)
    {
        rebuild_tx = true;
    }

    if (rebuild_ofdm)
    {
        run_reference_ofdm_test(sdr);
    }

    if (rebuild_tx)
    {
        prepare_test_tx_buffer(sdr);
    }

    ImGui::SeparatorText("Runtime");
    ImGui::Text("Estimated CFO: %.2f Hz", sdr->phy.estimated_cfo_hz);
    ImGui::Text("Application average %.3f ms/frame (%.1f FPS)", 1000.0f / io.Framerate, io.Framerate);
    ImGui::Text("Window size: %lfx%lf", ImGui::GetWindowSize().x, ImGui::GetWindowSize().y);
    ImGui::End();
}

void show_main_window(sdr_global_t *sdr)
{
    ImGui::Begin("Main", nullptr, ImGuiWindowFlags_MenuBar);
    if (ImGui::BeginTabBar("Main")) {
        if (ImGui::BeginTabItem("Real Time I/Q samples")) {
            show_iq_scatter_plot(sdr, sdr->phy.raw_samples);
            plot_spectrum("RX Spectrum", sdr->phy.spectrum_freq_hz, sdr->phy.spectrum_db);
            plot_complex_constellation("Matched Filter Constellation", sdr->phy.matched_samples, 2500.0);
            plot_complex_constellation("CFO Corrected Constellation", sdr->phy.cfo_corrected_samples, 2500.0);
            plot_complex_constellation("Symbol Sync Constellation", sdr->phy.symb_sync_samples, 2500.0);
            plot_complex_constellation("Costas Loop Constellation", sdr->phy.costas_sync_samples, 2500.0);

            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Test: PAM, QAM 4_2, Barker13")) {
            // test_header("End2End test", show_test_sdr_set, sdr);
            // test_header("TX side", show_tx_data, sdr);
            // test_header("Pulse Shaping", test_pulse_shaping, sdr);
            // test_header("RX from SDR", test_rx_from_sdr, sdr);
            // test_header("Matched Filter", test_rx_from_sdr_matched_filter, sdr);
            // test_header("Coarse Freq Sync", test_rx_from_sdr_coarse_freq_sync, sdr);
            // test_header("Symbol Sync", test_rx_from_sdr_symbol_sync, sdr);
            // test_header("Frequency Sync", test_rx_from_sdr_freq_sync, sdr);
            // test_header("Barker Code Correlation", test_rx_from_sdr_barker_corr, sdr);
            
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Test: BPSK, Barker13")) {
            test_header("RX from SDR", test_rx_from_sdr, sdr, sdr->test_bpsk_barker13);
            // test_header("TX side", show_tx_data, sdr);
            // test_header("Pulse Shaping", test_pulse_shaping, sdr);
            test_header("Matched Filter", test_rx_from_sdr_matched_filter, sdr, sdr->test_bpsk_barker13);
            test_header("Symbol Sync", test_rx_from_sdr_symbol_sync, sdr, sdr->test_bpsk_barker13);
            test_header("Frequency Sync", test_rx_from_sdr_freq_sync, sdr, sdr->test_bpsk_barker13);
            test_header("Barker Code Correlation", test_rx_from_sdr_barker_corr, sdr, sdr->test_bpsk_barker13);
            test_header("Demodulation", test_rx_from_sdr_barker_demodulation, sdr, sdr->test_bpsk_barker13);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("OFDM Reference")) {
            show_ofdm_reference_tab(sdr);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

void show_tx_data(sdr_global_t *sdr)
{
    static int rows = 2;
    static int cols = 1;
    static float rratios[] = {5, 5};
    static float cratios[] = {5, 5};
    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 50;
    win_size.x -= 50;
    float color[] = {3.0, 1.0};
    static ImPlotSubplotFlags flags = ImPlotSubplotFlags_None;
    if (ImPlot::BeginSubplots("My Subplots", rows, cols, win_size, flags, rratios, cratios)) {

        ImPlot::BeginPlot("Pulse Shaped", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &sdr->test_rx_sdr.pulse_shaped,
                    sdr->test_rx_sdr.pulse_shaped.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &sdr->test_rx_sdr.pulse_shaped,
                    sdr->test_rx_sdr.pulse_shaped.size());
        ImPlot::EndPlot();
                    

        ImPlot::BeginPlot("Samples to TX", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<int>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &sdr->test_rx_sdr.samples_to_tx,
                    sdr->test_rx_sdr.samples_to_tx.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<int>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &sdr->test_rx_sdr.samples_to_tx,
                    sdr->test_rx_sdr.samples_to_tx.size());
        ImPlot::EndPlot();

        ImPlot::EndSubplots();
    }
}

void test_rx_from_sdr_barker_demodulation(sdr_global_t *sdr,  test_set_t &test_set)
{
    ImGui::Text("TX bits: ");
    for (int i = 0; i < test_set.bit_array.size(); i++){
        ImGui::Text("%d", test_set.bit_array[i]);
        ImGui::SameLine();
    }
    
    ImGui::Text(" ");

    ImGui::Text("RX (demodulated) bits: ");
    for (int i = 0; i < test_set.demod_bit_array.size(); i++){
        ImGui::Text("%d", test_set.demod_bit_array[i]);
        ImGui::SameLine();
    }
}

void test_rx_from_sdr(sdr_global_t *sdr, test_set_t &test_set)
{
    static int rows = 3;
    static int cols = 1;
    static float rratios[] = {5, 5, 5,};
    static float cratios[] = {5, 5, 5};
    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 50;
    win_size.x -= 50;
    float color[] = {3.0, 1.0};
    static ImPlotSubplotFlags flags = ImPlotSubplotFlags_None;
    if (ImPlot::BeginSubplots("My Subplots", rows, cols, win_size, flags, rratios, cratios)) {

        ImPlot::BeginPlot("Several Buffers from RX SDR", ImVec2());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &test_rx_samples_bpsk_barker13,
                    test_rx_samples_bpsk_barker13.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &test_rx_samples_bpsk_barker13,
                    test_rx_samples_bpsk_barker13.size());
        ImPlot::EndPlot();


        ImPlot::BeginPlot("1 Buffer size = 1920 [samples]", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &test_set.channel_samples,
                    test_set.channel_samples.size());
        //ImPlot::SetNextLineStyle(ImVec4(0.0f, 10.0f, 0.0f, 1.0f), 2.0f);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &test_set.channel_samples,
                    test_set.channel_samples.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("1 Buffer size = 1920 [samples] Constellation", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotScatterG(
                "I/Q",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &test_set.channel_samples,
                test_set.channel_samples.size());
        ImPlot::EndPlot();

        ImPlot::EndSubplots();
    }
    
}

void test_rx_from_sdr_matched_filter(sdr_global_t *sdr, test_set_t &test_set)
{

    static int rows = 2;
    static int cols = 1;
    static float rratios[] = {5, 5};
    static float cratios[] = {5, 5};
    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 50;
    win_size.x -= 50;
    float color[] = {3.0, 1.0};
    static ImPlotSubplotFlags flags = ImPlotSubplotFlags_None;
    if (ImPlot::BeginSubplots("My Subplots", rows, cols, win_size, flags, rratios, cratios)) {

        ImPlot::BeginPlot("Matched filter", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &test_set.matched_samples,
                    test_set.matched_samples.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &test_set.matched_samples,
                    test_set.matched_samples.size());
        ImPlot::EndPlot();
        ImPlot::BeginPlot("Matched filter Constellation", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotScatterG(
                "I/Q",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &test_set.matched_samples,
                test_set.matched_samples.size());
        ImPlot::EndPlot();

        ImPlot::EndSubplots();
    }

}

void test_rx_from_sdr_coarse_freq_sync(sdr_global_t *sdr)
{
    static int rows = 5;
    static int cols = 1;
    static float rratios[] = {5, 5, 5, 5, 5};
    static float cratios[] = {5, 5, 5, 5, 5};
    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 50;
    win_size.x -= 50;
    float color[] = {3.0, 1.0};
    static ImPlotSubplotFlags flags = ImPlotSubplotFlags_None;
    if (ImPlot::BeginSubplots("My Subplots", rows, cols, win_size, flags, rratios, cratios)) {

        // ImPlot::BeginPlot("FFT In", ImVec2());
        // ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        // ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        // ImPlot::PlotLineG(
        //             "I",
        //             [](int idx, void* data) {
        //                 auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
        //                 return ImPlotPoint(idx, vec[idx].real());
        //             },
        //             &sdr->test_rx_sdr.fft_in_samples,
        //             sdr->test_rx_sdr.fft_in_samples.size());
        // ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        // ImPlot::PlotLineG(
        //             "Q",
        //             [](int idx, void* data) {
        //                 auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
        //                 return ImPlotPoint(idx, vec[idx].imag());
        //             },
        //             &sdr->test_rx_sdr.fft_in_samples,
        //             sdr->test_rx_sdr.fft_in_samples.size());
        // ImPlot::EndPlot();

        ImPlot::BeginPlot("FFT Out", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &sdr->test_rx_sdr.fft_out_samples,
                    sdr->test_rx_sdr.fft_out_samples.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &sdr->test_rx_sdr.fft_out_samples,
                    sdr->test_rx_sdr.fft_out_samples.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("FFT abs()", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLine("Abs(fftshift(fft(samples)))", sdr->test_rx_sdr.fft_out_abs.data(), sdr->test_rx_sdr.fft_out_abs.size());
        ImPlot::EndPlot();

        
        ImPlot::BeginPlot("Coarse Freq Constellation", ImVec2());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0], ImPlotColormap_Plasma));
        ImPlot::PlotScatterG(
                "I/Q",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &sdr->test_rx_sdr.coarsed_samples,
                sdr->test_rx_sdr.coarsed_samples.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("Coarse Freq Constellation", ImVec2());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0], ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &sdr->test_rx_sdr.coarsed_samples,
                    sdr->test_rx_sdr.coarsed_samples.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &sdr->test_rx_sdr.coarsed_samples,
                    sdr->test_rx_sdr.coarsed_samples.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("Baseband shift Constellation", ImVec2());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0], ImPlotColormap_Plasma));
        ImPlot::PlotScatterG(
                "I/Q",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &sdr->test_rx_sdr.shifted_before_cl,
                sdr->test_rx_sdr.shifted_before_cl.size());
        ImPlot::EndPlot();


        
        
        ImPlot::EndSubplots();
    }
}

void test_rx_from_sdr_symbol_sync(sdr_global_t *sdr, test_set_t &test_set)
{

    static int rows = 2;
    static int cols = 1;
    static float rratios[] = {5, 5};
    static float cratios[] = {5, 5};

    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 50;
    win_size.x -= 50;
    float color[] = {3.0, 1.0};
    static ImPlotSubplotFlags flags = ImPlotSubplotFlags_None;
    if (ImPlot::BeginSubplots("My Subplots", rows, cols, win_size, flags, rratios, cratios)) {

        ImPlot::BeginPlot("TED samples", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &test_set.ted_samples,
                    test_set.ted_samples.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1], ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &test_set.ted_samples,
                    test_set.ted_samples.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("TED samples Constellation", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0], ImPlotColormap_Plasma));
        ImPlot::PlotScatterG(
                "I/Q",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &test_set.ted_samples,
                test_set.ted_samples.size());
        ImPlot::EndPlot();

        ImPlot::EndSubplots();
        
    }

}

void test_rx_from_sdr_freq_sync(sdr_global_t *sdr,  test_set_t &test_set)
{

    static int rows = 2;
    static int cols = 1;
    static float rratios[] = {5, 5};
    static float cratios[] = {5, 5};

    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 50;
    win_size.x -= 50;
    float color[] = {3.0, 1.0};
    static ImPlotSubplotFlags flags = ImPlotSubplotFlags_None;
    if (ImPlot::BeginSubplots("My Subplots", rows, cols, win_size, flags, rratios, cratios)) {

        ImPlot::BeginPlot("Costas Loop Constellation", ImVec2());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0], ImPlotColormap_Plasma));
        ImPlot::PlotScatterG(
                "I/Q",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &test_set.costas_samples,
                test_set.costas_samples.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("Costas Loop Time", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &test_set.costas_samples,
                    test_set.costas_samples.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &test_set.costas_samples,
                    test_set.costas_samples.size());
        ImPlot::EndPlot();
        

        ImPlot::EndSubplots();
    }

}

void test_pulse_shaping(sdr_global_t *sdr)
{
    test_srrc(sdr);
    test_hamming(sdr);
    test_sinc(sdr);
}

void test_rx_from_sdr_barker_corr(sdr_global_t *sdr,  test_set_t &test_set)
{
    static int rows = 2;
    static int cols = 1;
    static float rratios[] = {5, 5};
    static float cratios[] = {5, 5};

    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 50;
    win_size.x -= 50;
    float color[] = {3.0, 1.0};
    static ImPlotSubplotFlags flags = ImPlotSubplotFlags_None;
    if (ImPlot::BeginSubplots("My Subplots", rows, cols, win_size, flags, rratios, cratios)) {

        ImPlot::BeginPlot("Нормировка по единице", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &test_set.quantalph,
                    test_set.quantalph.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &test_set.quantalph,
                    test_set.quantalph.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("Корреляция по Баркеру (13 бит)", ImVec2());
        ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[0],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "I",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].real());
                    },
                    &test_set.barker_correlation,
                    test_set.barker_correlation.size());
        ImPlot::SetNextLineStyle(ImPlot::SampleColormap(color[1],ImPlotColormap_Plasma));
        ImPlot::PlotLineG(
                    "Q",
                    [](int idx, void* data) {
                        auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                        return ImPlotPoint(idx, vec[idx].imag());
                    },
                    &test_set.barker_correlation,
                    test_set.barker_correlation.size());
        ImPlot::EndPlot();

        ImPlot::EndSubplots();
    }
}

void test_sinc(sdr_global_t *sdr)
{
    std::vector<double> x = linspace(-4, 4, 41);
    std::vector<double> val = sinc(x);
    ImPlot::BeginPlot("sinc()", ImVec2());
    ImPlot::PlotLine("Sinc", val.data(), val.size());
    ImPlot::EndPlot();
}

void test_srrc(sdr_global_t *sdr)
{

    if(ImPlot::BeginPlot("1. SRRC", ImVec2())){
        ImPlot::SetupAxisLimits(ImAxis_Y1, -1.0, 1.0);
        ImPlot::SetupAxisLimits(ImAxis_X1, 30.0, 70.0);
        //ImPlot::SetupLegend(ImPlotLocation_NorthWest, ImPlotLegendFlags_Reverse);
        int over_samp_rate = 10;
        int syms = 5;
        double beta[5] = {0, 0.25, 0.5, 0.75, 1};
        std::vector<double> s1 = srrc(syms, beta[0], over_samp_rate, 0);
        std::vector<double> s2 = srrc(syms, beta[1], over_samp_rate, 0);
        std::vector<double> s3 = srrc(syms, beta[2], over_samp_rate, 0);
        std::vector<double> s4 = srrc(syms, beta[3], over_samp_rate, 0);
        std::vector<double> s5 = srrc(syms, beta[4], over_samp_rate, 0);
        ImPlot::PlotLine("beta = 0",s1.data(),s1.size());
        ImPlot::PlotLine("beta = 0.25",s2.data(),s2.size());
        ImPlot::PlotLine("beta = 0.50",s3.data(),s3.size());
        ImPlot::PlotLine("beta = 0.75",s4.data(),s4.size());
        ImPlot::PlotLine("beta = 1",s5.data(),s5.size());
        ImPlot::EndPlot();
    }
}

void test_hamming(sdr_global_t *sdr)
{
    if (ImPlot::BeginPlot("Hamming", ImVec2()))
    {
        ImPlot::SetupAxisLimits(ImAxis_Y1, -1.0, 1.0);
        int M = 40;
        std::vector<double> s10 = hamming(M);
        ImPlot::PlotLine("Hamming",s10.data(),s10.size());
        ImPlot::EndPlot();
    }
}

void show_iq_scatter_plot(sdr_global_t *sdr, std::vector< std::complex<double> > &samples)
{
    plot_complex_constellation("Raw I/Q Constellation", samples, 2500.0);
}

void show_test_sdr_set(sdr_global_t *sdr)
{
    static int rows = 7;
    static int cols = 1;
    static float rratios[] = {5, 5, 5, 5, 5, 5, 5};
    static float cratios[] = {5, 5, 5, 5, 5, 5, 5};
    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 50;
    win_size.x -= 50;
    static ImPlotSubplotFlags flags = ImPlotSubplotFlags_ShareItems | ImPlotSubplotFlags_NoLegend;
    // ImGui::CheckboxFlags("ImPlotSubplotFlags_LinkRows", (unsigned int*)&flags, ImPlotSubplotFlags_LinkRows);
    // ImGui::CheckboxFlags("ImPlotSubplotFlags_LinkCols", (unsigned int*)&flags, ImPlotSubplotFlags_LinkCols);
    if (ImPlot::BeginSubplots("My Subplots", rows, cols, win_size, flags, rratios, cratios)) {

        ImPlot::BeginPlot("1. Generate bit array", ImVec2(), ImPlotFlags_NoLegend);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -2.0, 2.0);
        ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle);
        ImPlot::PlotStems("Mouse Y", sdr->test_set.xAxis.data(), sdr->test_set.bit_array.data(), sdr->test_set.N, 0);
        ImPlot::EndPlot();

        ImPlot::BeginPlot("2. Modulated Samples", ImVec2(), ImPlotFlags_NoLegend);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -2.0, 2.0);
        ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(idx, vec[idx].real());
                },
                &sdr->test_set.modulated_array,
                sdr->test_set.modulated_array.size());
        ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(idx, vec[idx].imag());
                },
                &sdr->test_set.modulated_array,
                sdr->test_set.modulated_array.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("2. Modulated Constellation", ImVec2(), ImPlotFlags_NoLegend);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -2.0, 2.0);
        ImPlot::SetupAxisLimits(ImAxis_X1, -2.0, 2.0);
        ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &sdr->test_set.modulated_array,
                sdr->test_set.modulated_array.size());
        ImPlot::EndPlot();
    
        ImPlot::BeginPlot("3. Upsampling", ImVec2(), ImPlotFlags_NoLegend);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -2.0, 2.0);
        ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(idx, vec[idx].real());
                },
                &sdr->test_set.upsampled_bit_array,
                sdr->test_set.upsampled_bit_array.size());
        ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(idx, vec[idx].imag());
                },
                &sdr->test_set.upsampled_bit_array,
                sdr->test_set.upsampled_bit_array.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("4. Pulse shaping", ImVec2(), ImPlotFlags_NoLegend);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -2.0, 2.0);
        ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(idx, vec[idx].real());
                },
                &sdr->test_set.pulse_shaped,
                sdr->test_set.pulse_shaped.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("6. TED", ImVec2(), ImPlotFlags_NoLegend);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -11.0, 11.0);
        ImPlot::PlotLineG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(idx, vec[idx].real());
                },
                &sdr->test_set.matched_samples,
                sdr->test_set.matched_samples.size());
        ImPlot::PlotLineG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(idx, vec[idx].imag());
                },
                &sdr->test_set.matched_samples,
                sdr->test_set.matched_samples.size());
        ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle);
        ImPlot::PlotStems("Stems 2", sdr->test_set.xAxis_upsampled.data(), sdr->test_set.ted_indexes.data(),sdr->test_set.ted_indexes.size());
        ImPlot::EndPlot();

        ImPlot::BeginPlot("7. Costas Loop Constellation", ImVec2(), ImPlotFlags_NoLegend);
        ImPlot::SetupAxisLimits(ImAxis_Y1, -2.0, 2.0);
        ImPlot::SetupAxisLimits(ImAxis_X1, -2.0, 2.0);
        ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec = *static_cast<std::vector<std::complex<double>>*>(data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &sdr->test_set.costas_samples,
                sdr->test_set.costas_samples.size());
        ImPlot::EndPlot();

        ImPlot::EndSubplots();
    }

}
