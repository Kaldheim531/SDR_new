#include <vector>
#include <iostream>
#include <numeric>
#include <cmath>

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
#include "freq_sync.h"
#include "ofdm.h"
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
    static int counter = 0;
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    ImGui::Begin("Properties");
    if (ImGui::Button("Button"))
        counter++;
    ImGui::Text("counter = %d", counter);
    ImGui::Text("Application average %.3f ms/frame (%.1f FPS)", 1000.0f / io.Framerate, io.Framerate);
    ImGui::Text("Window size: %lfx%lf", ImGui::GetWindowSize().x, ImGui::GetWindowSize().y);
    ImGui::End();
}

void show_main_window(sdr_global_t *sdr)
{
    ImGui::Begin("Main", nullptr, ImGuiWindowFlags_MenuBar);
    if (ImGui::BeginTabBar("Main")) {
        if (ImGui::BeginTabItem("Real Time I/Q samples")) {
            ImVec2 win_size = ImGui::GetWindowSize();
            win_size.y -= 50;
            win_size.x -= 50;
            show_iq_scatter_plot(sdr, sdr->phy.raw_samples);
            //show_iq_scatter_plot(sdr, sdr->phy.matched_samples);

            ImPlot::BeginPlot("Pulse Shaping ConstellationPlot");
            ImPlot::SetupAxes("I","Q");
            ImPlot::SetupAxisLimits(ImAxis_X1, -2500.0, 2500.0); // 12-bit АЦП
            ImPlot::SetupAxisLimits(ImAxis_Y1, -2500.0, 2500.0); // 12-bit АЦП
            ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, 1.8); // Тип и размер точек
            ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec =
                        *static_cast<std::vector<std::complex<double>>*>(
                            data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &sdr->phy.matched_samples,
                sdr->phy.matched_samples.size());
            ImPlot::EndPlot();

            ImPlot::BeginPlot("Symb sync ConstellationPlot");
            ImPlot::SetupAxes("I","Q");
            ImPlot::SetupAxisLimits(ImAxis_X1, -2500.0, 2500.0); // 12-bit АЦП
            ImPlot::SetupAxisLimits(ImAxis_Y1, -2500.0, 2500.0); // 12-bit АЦП
            ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, 1.8); // Тип и размер точек
            ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec =
                        *static_cast<std::vector<std::complex<double>>*>(
                            data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &sdr->phy.symb_sync_samples,
                sdr->phy.symb_sync_samples.size());
            ImPlot::EndPlot();

            ImPlot::BeginPlot("Costas Loop ConstellationPlot");
            ImPlot::SetupAxes("I","Q");
            ImPlot::SetupAxisLimits(ImAxis_X1, -2500.0, 2500.0); // 12-bit АЦП
            ImPlot::SetupAxisLimits(ImAxis_Y1, -2500.0, 2500.0); // 12-bit АЦП
            ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, 1.8); // Тип и размер точек
            ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec =
                        *static_cast<std::vector<std::complex<double>>*>(
                            data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &sdr->phy.costas_sync_samples,
                sdr->phy.costas_sync_samples.size());
            ImPlot::EndPlot();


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

        // Вкладка: коррекция частотного смещения по преамбуле
        if (ImGui::BeginTabItem("Freq Offset Correction")) {
            show_freq_offset_correction(sdr);
            ImGui::EndTabItem();
        }

        // Вкладка: OFDM модулятор/демодулятор
        if (ImGui::BeginTabItem("OFDM")) {
            show_ofdm_demo(sdr);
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
    // Отображаем на графике сэмплы
    {
        //ImVec2 plotSize(500, 600);
        //ImGui::Begin("Test for I/Q samples update in Scatter plot");
        ImVec2 win_size = ImGui::GetWindowSize();
        win_size.y -= 50;
        win_size.x -= 50;
        if (!samples.empty()) {
            ImPlot::BeginPlot("ConstellationPlot");
            ImPlot::SetupAxes("I","Q");
            ImPlot::SetupAxisLimits(ImAxis_X1, -2500.0, 2500.0); // 12-bit АЦП
            ImPlot::SetupAxisLimits(ImAxis_Y1, -2500.0, 2500.0); // 12-bit АЦП
            ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, 1.8); // Тип и размер точек
            ImPlot::PlotScatterG(
                "Signal",
                [](int idx, void* data) {
                    auto& vec =
                        *static_cast<std::vector<std::complex<double>>*>(
                            data);
                    return ImPlotPoint(vec[idx].real(), vec[idx].imag());
                },
                &samples,
                samples.size());
            ImPlot::EndPlot();
        }
    
        //ImGui::End();
    }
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

// Вкладка: оценка и коррекция частотного смещения по преамбуле (методичка занятие 18)
void show_freq_offset_correction(sdr_global_t *sdr)
{
    // Параметры можно менять в UI
    static int Nt = 16;  // длина одной половины преамбулы
    static int L  = 1;   // начальный индекс суммирования (1 или 2)
    static bool computed = false;

    ImGui::SeparatorText("Параметры оценки смещения");
    ImGui::SliderInt("Nt (длина половины преамбулы)", &Nt, 4, 64);
    ImGui::SliderInt("L (задержка канала)", &L, 1, 4);

    if (ImGui::Button("Оценить и скорректировать")) {
        // Берём отсчёты после согласованного фильтра из barker13 теста
        auto &samples = sdr->test_bpsk_barker13.matched_samples;
        if ((int)samples.size() >= 2 * Nt) {
            sdr->freq_corr.estimated_eps = estimate_freq_offset(samples, Nt, L);
            sdr->freq_corr.corrected_samples = correct_freq_offset(samples, sdr->freq_corr.estimated_eps);
            computed = true;
        }
    }

    ImGui::SameLine();
    ImGui::Text("Оценка epsilon: %.6f", sdr->freq_corr.estimated_eps);

    if (!computed || sdr->freq_corr.corrected_samples.empty()) {
        ImGui::TextDisabled("Нажмите кнопку для вычисления.");
        return;
    }

    auto &raw     = sdr->test_bpsk_barker13.matched_samples;
    auto &corr    = sdr->freq_corr.corrected_samples;
    int   n_show  = (int)std::min(raw.size(), corr.size());

    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 120;
    win_size.x -= 20;

    static int   rows = 2;
    static int   cols = 2;
    static float rr[] = {5, 5};
    static float cr[] = {5, 5};
    static ImPlotSubplotFlags spflags = ImPlotSubplotFlags_None;

    if (ImPlot::BeginSubplots("##freqcorr", rows, cols, win_size, spflags, rr, cr)) {

        // График 1: I/Q во времени до коррекции
        ImPlot::BeginPlot("До коррекции (время)");
        ImPlot::SetupLegend(ImPlotLocation_NorthWest);
        ImPlot::PlotLineG("I", [](int i, void *d){
            auto *v = (std::vector<std::complex<double>>*)d;
            return ImPlotPoint(i, (*v)[i].real());
        }, &raw, n_show);
        ImPlot::PlotLineG("Q", [](int i, void *d){
            auto *v = (std::vector<std::complex<double>>*)d;
            return ImPlotPoint(i, (*v)[i].imag());
        }, &raw, n_show);
        ImPlot::EndPlot();

        // График 2: I/Q во времени после коррекции
        ImPlot::BeginPlot("После коррекции (время)");
        ImPlot::SetupLegend(ImPlotLocation_NorthWest);
        ImPlot::PlotLineG("I", [](int i, void *d){
            auto *v = (std::vector<std::complex<double>>*)d;
            return ImPlotPoint(i, (*v)[i].real());
        }, &corr, n_show);
        ImPlot::PlotLineG("Q", [](int i, void *d){
            auto *v = (std::vector<std::complex<double>>*)d;
            return ImPlotPoint(i, (*v)[i].imag());
        }, &corr, n_show);
        ImPlot::EndPlot();

        // График 3: созвездие до
        ImPlot::BeginPlot("Созвездие до коррекции");
        ImPlot::SetupAxes("I", "Q");
        ImPlot::PlotScatterG("I/Q", [](int i, void *d){
            auto *v = (std::vector<std::complex<double>>*)d;
            return ImPlotPoint((*v)[i].real(), (*v)[i].imag());
        }, &raw, n_show);
        ImPlot::EndPlot();

        // График 4: созвездие после
        ImPlot::BeginPlot("Созвездие после коррекции");
        ImPlot::SetupAxes("I", "Q");
        ImPlot::PlotScatterG("I/Q", [](int i, void *d){
            auto *v = (std::vector<std::complex<double>>*)d;
            return ImPlotPoint((*v)[i].real(), (*v)[i].imag());
        }, &corr, n_show);
        ImPlot::EndPlot();

        ImPlot::EndSubplots();
    }
}

// Вкладка: демонстрация OFDM (занятия 18-24)
void show_ofdm_demo(sdr_global_t *sdr)
{
    static int  Nc        = 16;
    static int  cp_len    = 4;
    static int  num_syms  = 4;
    static bool computed  = false;

    ImGui::SeparatorText("Параметры OFDM");
    ImGui::SliderInt("Nc (поднесущих)", &Nc, 4, 64);
    ImGui::SliderInt("CP length",       &cp_len, 0, 16);
    ImGui::SliderInt("Символов в кадре", &num_syms, 1, 16);

    if (ImGui::Button("Сформировать и принять OFDM кадр")) {
        ofdm_params_t params;
        params.Nc     = Nc;
        params.cp_len = cp_len;

        // Генерируем случайные биты (BPSK — 1 бит / поднесущую / символ)
        sdr->ofdm.tx_bits = generate_bit_array(Nc * num_syms);
        sdr->ofdm.Nc      = Nc;
        sdr->ofdm.cp_len  = cp_len;

        // Передатчик
        sdr->ofdm.tx_samples = ofdm_frame_tx(sdr->ofdm.tx_bits, params);

        // Простая модель канала: AWGN (без шума для демонстрации)
        std::vector<std::complex<double>> rx = sdr->ofdm.tx_samples;

        // Получаем символы на поднесущих
        sdr->ofdm.rx_symbols.clear();
        int sym_len = Nc + cp_len;
        for (int s = 0; s < num_syms; s++) {
            int start = s * sym_len;
            if (start + sym_len > (int)rx.size()) break;
            std::vector<std::complex<double>> chunk(rx.begin() + start, rx.begin() + start + sym_len);
            auto fd = ofdm_demodulate(chunk, params);
            sdr->ofdm.rx_symbols.insert(sdr->ofdm.rx_symbols.end(), fd.begin(), fd.end());
        }

        // Демодуляция (BPSK)
        sdr->ofdm.rx_bits = ofdm_frame_rx(rx, params, num_syms);

        // BER
        int errors = 0;
        int cmp_len = (int)std::min(sdr->ofdm.tx_bits.size(), sdr->ofdm.rx_bits.size());
        for (int i = 0; i < cmp_len; i++) {
            if (sdr->ofdm.tx_bits[i] != sdr->ofdm.rx_bits[i]) errors++;
        }
        sdr->ofdm.ber = cmp_len > 0 ? (double)errors / cmp_len : 0.0;
        computed = true;
    }

    if (!computed) {
        ImGui::TextDisabled("Нажмите кнопку для формирования OFDM кадра.");
        return;
    }

    ImGui::Text("BER (без канала): %.4f  |  Передано бит: %d  |  Принято бит: %d",
        sdr->ofdm.ber, (int)sdr->ofdm.tx_bits.size(), (int)sdr->ofdm.rx_bits.size());

    ImVec2 win_size = ImGui::GetWindowSize();
    win_size.y -= 140;
    win_size.x -= 20;

    static int   rows = 2;
    static int   cols = 2;
    static float rr[] = {5, 5};
    static float cr[] = {5, 5};
    static ImPlotSubplotFlags spflags = ImPlotSubplotFlags_None;

    if (ImPlot::BeginSubplots("##ofdm", rows, cols, win_size, spflags, rr, cr)) {

        // TX отсчёты во времени (вещественная часть)
        auto &tx = sdr->ofdm.tx_samples;
        ImPlot::BeginPlot("TX OFDM (время, Re)");
        ImPlot::PlotLineG("Re", [](int i, void *d){
            auto *v = (std::vector<std::complex<double>>*)d;
            return ImPlotPoint(i, (*v)[i].real());
        }, &tx, (int)tx.size());
        ImPlot::EndPlot();

        // Созвездие принятых символов на поднесущих
        auto &rx_sym = sdr->ofdm.rx_symbols;
        ImPlot::BeginPlot("Принятые символы (созвездие)");
        ImPlot::SetupAxes("I", "Q");
        ImPlot::PlotScatterG("I/Q", [](int i, void *d){
            auto *v = (std::vector<std::complex<double>>*)d;
            return ImPlotPoint((*v)[i].real(), (*v)[i].imag());
        }, &rx_sym, (int)rx_sym.size());
        ImPlot::EndPlot();

        // Спектр TX кадра (модуль БПФ)
        {
            static std::vector<double> spectrum;
            spectrum.resize(tx.size());
            // Вычисляем через ручное DFT для первых Nc отсчётов (только для отображения)
            // Используем уже имеющиеся данные rx_symbols которые = результат БПФ каждого символа
            if (!rx_sym.empty()) {
                spectrum.resize(rx_sym.size());
                for (int k = 0; k < (int)rx_sym.size(); k++) {
                    spectrum[k] = std::abs(rx_sym[k]);
                }
            }
            ImPlot::BeginPlot("Спектр (|FFT| поднесущих)");
            ImPlot::SetupAxes("Поднесущая k", "|S(k)|");
            ImPlot::PlotLine("Спектр", spectrum.data(), (int)spectrum.size());
            ImPlot::EndPlot();
        }

        // Переданные vs принятые биты
        {
            static std::vector<float> tx_b, rx_b;
            int n = (int)std::min(sdr->ofdm.tx_bits.size(), (size_t)64);
            tx_b.resize(n);
            rx_b.resize(n);
            for (int i = 0; i < n; i++) {
                tx_b[i] = (float)sdr->ofdm.tx_bits[i];
                rx_b[i] = (float)sdr->ofdm.rx_bits[i] + 1.5f;  // смещаем чтобы не перекрывались
            }
            ImPlot::BeginPlot("Биты TX (нижний ряд) и RX (верхний ряд)");
            ImPlot::SetupAxisLimits(ImAxis_Y1, -0.5, 3.5);
            ImPlot::PlotStems("TX bits", tx_b.data(), n);
            ImPlot::PlotStems("RX bits", rx_b.data(), n);
            ImPlot::EndPlot();
        }

        ImPlot::EndSubplots();
    }
}
