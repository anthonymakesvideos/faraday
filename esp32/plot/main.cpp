#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_opengl3_loader.h"
#include "implot.h"
#include <SDL.h>
#include <iostream>
#include <string>
#include <deque>
#include <vector>
#include <cmath>
// #include <chrono>
#include <thread>
#include <atomic>
#include <mutex>

#ifdef __APPLE__
#include <unistd.h>
#include <fcntl.h>
#endif

using namespace std::chrono_literals;

struct DataPoint {
    double time_sec = 0.0;
    double value = 0.0;
};

std::deque<DataPoint> adc_data;
std::deque<DataPoint> angle_raw;
std::deque<DataPoint> angle_processed;

std::mutex data_mutex;
std::atomic<bool> running{true};
double start_time = -1.0;
const size_t MAX_POINTS = 60000;

bool paused = false;
std::vector<double> plot_t, plot_adc, plot_raw, plot_proc;

// ====================== Update plot vectors ======================
void update_plot_vectors() {
    std::lock_guard<std::mutex> lock(data_mutex);
    plot_t.clear(); 
    plot_adc.clear(); 
    plot_raw.clear(); 
    plot_proc.clear();

    for (const auto& p : adc_data) {
        plot_t.push_back(p.time_sec);
        plot_adc.push_back(p.value);
    }
    for (const auto& p : angle_raw) {
        plot_raw.push_back(p.value);
    }   
    for (const auto& p : angle_processed) {
        plot_proc.push_back(p.value);
    } 
}

// ====================== ANGLE PROCESSING ======================
double process_angle(double raw_deg) {
    double rad = raw_deg * M_PI / 180.0;
    double num = 1.5 * std::cos(rad);
    double den = 3.25 - 1.5 * std::sin(rad);
    if (std::abs(den) < 1e-9){
        return 0.0;
    } 
    return std::atan(num / den) * 180.0 / M_PI;
}

// ====================== PARSER ======================
bool parse_line(const std::string& raw_line, double& ts, double& val) {
    std::string line = raw_line;
    
    // Remove ANSI escape sequences
    size_t pos = 0;
    while ((pos = line.find("\x1B[", pos)) != std::string::npos) {
        size_t end = line.find('m', pos);
        if (end != std::string::npos){
            line.erase(pos, end - pos + 1);
            pos = 0; // Reset position to start searching again
        }
        else {
            break;
        }
    }

    // Remove any remaining color codes (like [0;32m )
    while ((pos = line.find("\x1B")) != std::string::npos) {
        size_t end = line.find('m', pos);
        if (end != std::string::npos) {
            line.erase(pos, end - pos + 1);
            pos = 0; // Reset position to start searching again
        } else {
            line.erase(pos); // Remove everything from the escape sequence to the end of the line
            // break;
        }
    }

    // Trim whitespace
    line.erase(0, line.find_first_not_of(" \t\r\n"));
    line.erase(line.find_last_not_of(" \t\r\n") + 1);

    if (line.empty()) {
        return false;
    }

    try {
        if (line.starts_with("ADC,")) {
            size_t c1 = line.find(',', 4);
            if (c1 != std::string::npos) {
                ts = std::stod(line.substr(4, c1-4));
                val = std::stod(line.substr(c1+1));
                return true;
            }
        }
        else if (line.starts_with("ANGLE,")) {
            size_t c1 = line.find(',', 6);
            if (c1 != std::string::npos) {
                ts = std::stod(line.substr(6, c1-6));
                val = std::stod(line.substr(c1+1));
                return true;
            }
        }
    } catch (...) {
        return false;
    }
    return false;
}

// ====================== DATA THREAD ======================
void data_ingestion_thread() {
    std::string line;
    while (running) {
        if (!std::getline(std::cin, line)) {
            if (std::cin.eof()) {
                break;
            }
            std::cin.clear();
            std::this_thread::sleep_for(2ms);
            continue;
        }
        if (line.empty()) continue;

        double ts = 0.0, val = 0.0;
        if (!parse_line(line, ts, val)) {
            continue;
        }

        if (start_time < 0.0) {
            start_time = ts;
        }

        double rel_time = (ts - start_time) / 1e6;

        std::lock_guard<std::mutex> lock(data_mutex);

        if (line.starts_with("ADC,")) {
            adc_data.push_back({rel_time, val});
            if (adc_data.size() > MAX_POINTS) {
                adc_data.pop_front();
            }
        } 
        else if (line.starts_with("ANGLE,")) {
            double corrected = process_angle(val);
            angle_raw.push_back({rel_time, val});
            angle_processed.push_back({rel_time, corrected});
            if (angle_raw.size() > MAX_POINTS) {
                angle_raw.pop_front();
                angle_processed.pop_front();
            }
        }
    }
}

// ====================== MAIN ======================
int main(int argc, char* argv[]) {
    std::cout << "=== ESP32 Real-time ADC + Angle Monitor ===\n";
    std::cout << "Usage: idf.py monitor | ./plot/build/esp_monitor\n\n";

    // Start data thread
    std::thread data_thread(data_ingestion_thread);

    // SDL + OpenGL Setup
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << std::endl;
        return -1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);

    SDL_Window* window = SDL_CreateWindow("ESP32 Real-time Monitor", 
        SDL_WINDOWPOS_CENTERED, 
        SDL_WINDOWPOS_CENTERED,
        1400, 
        820, 
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE
    );

    SDL_GLContext gl_context = SDL_GL_CreateContext(window);
    SDL_GL_MakeCurrent(window, gl_context);
    SDL_GL_SetSwapInterval(1); // VSync

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImPlot::CreateContext();

    ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
    #ifdef __APPLE__
        ImGui_ImplOpenGL3_Init("#version 150");
    #else
        ImGui_ImplOpenGL3_Init("#version 130");
    #endif

    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT) {
                running = false;
            }
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        // === GUI Rendering ===
        ImGui::Begin("ESP32 Real-time Monitor", 
            nullptr, 
            ImGuiWindowFlags_NoTitleBar
        );

        ImGui::Checkbox("Pause Plot", &paused);
        ImGui::SameLine();
        ImGui::Text("Buffer: ADC = %zu | Angle = %zu", 
                    adc_data.size(), 
                    angle_raw.size() 
                    );
        
        ImVec2 avail = ImGui::GetContentRegionAvail();
        avail.y = (avail.y - 60) / 2.0f; // Split the available height for two plots

        double latest_time = plot_t.empty() ? 0.0 : plot_t.back();

        if (!paused) {
            update_plot_vectors(); // Only rebuild plot when not paused
            latest_time = plot_t.empty() ? 0.0 : plot_t.back();
        }

        // ADC Plot
        if (ImPlot::BeginPlot("ADC Signal", avail)) { 
            ImPlot::SetupAxis(ImAxis_X1, "Time (seconds)");
            ImPlot::SetupAxis(ImAxis_Y1, "ADC Value");
            
            if (!plot_t.empty()) {
                ImPlot::SetupAxisLimits(ImAxis_X1,
                                        std::max(0.0, latest_time - 300.0),
                                        latest_time + 5.0,
                                        ImGuiCond_Always
                );
                ImPlot::SetupAxisLimits(ImAxis_Y1, 
                                        -0.05, 
                                        0.25,
                                        ImGuiCond_Always
                );
            }

            if (!plot_t.empty()) {
                ImPlot::PlotLine("ADC", plot_t.data(), plot_adc.data(), (int)plot_t.size());
            }
            ImPlot::EndPlot();
        }

        // Angle Plot
        if (ImPlot::BeginPlot("Angle", avail)) { 
            ImPlot::SetupAxis(ImAxis_X1, "Time (s)");
            ImPlot::SetupAxis(ImAxis_Y1, "Angle (°)");
            if (!plot_t.empty())  
            {
                // double latest_time = plot_t.back();
                ImPlot::SetupAxisLimits(ImAxis_X1,
                                        std::max(0.0, latest_time - 300.0),
                                        latest_time + 5.0,
                                        ImGuiCond_Always
                );
                ImPlot::SetupAxisLimits(ImAxis_Y1, 
                                        -40, 
                                        50, 
                                        ImGuiCond_Always
                );
            // }

            // if (!plot_t.empty()) {
                // ImPlot::PlotLine("Raw Angle", plot_t.data(), plot_raw.data(), (int)plot_t.size());
                ImPlot::PlotLine("Processed Angle", plot_t.data(), plot_proc.data(), (int)plot_t.size());
            }
            ImPlot::EndPlot();
        }
            
        ImGui::End();

        // Rendering
        ImGui::Render();
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window);

        std::this_thread::sleep_for(6ms);
    }

    running = false;
    if (data_thread.joinable()) {
        data_thread.join();
    }

    // Cleanup
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImPlot::DestroyContext();
    ImGui::DestroyContext();
    SDL_GL_DeleteContext(gl_context);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}