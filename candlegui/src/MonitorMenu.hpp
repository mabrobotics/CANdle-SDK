#include <iostream>

#include "BusActuatorsMenu.hpp"
#include "imgui.h"
#include "implot.h"

#include "commonMemory.hpp"
#include <filesystem>
#include <memory>

class MonitorMenu
{
  public:
    MonitorMenu(std::shared_ptr<commonMemory_S> commonMemory,
                std::shared_ptr<globalMemory_S> globalMemory,
                ImGuiIO&                        io);

    void drawMonitorMenu();
    void refreshRecordingList();
    void updateRecordingState();
    // Record timer
    std::chrono::steady_clock::time_point recordTimeStart;

    void setData(std::shared_ptr<commonMemory_S> data)
    {
        m_data = data;
    }

  private:
    std::shared_ptr<commonMemory_S> m_data;
    std::shared_ptr<globalMemory_S> m_global;
    ImGuiIO&                        m_io;

    std::vector<MDStatus_S> MonitorMenuMDStatus;

    // Dimensions of windows
    float canBusInfoBarHeight  = 170.0f;
    float liveValuesMenuHeight = 170.0f;
    float recordDataMenuHeight;
    float halfOfMiddleMenuWidth = 0.0f;

    // Recording variables
    std::vector<std::string> recordingFiles;
    int                      selectedRecording = -1;
    bool                     guiWasRecording   = false;
    bool                     exportOk          = false;

    // Logging CLI
    bool logAutoScroll       = true;
    bool openBiggerScreenCLI = false;

    // Plots variables
    bool openBiggerScreenVel        = false;
    bool openBiggerScreenPos        = false;
    bool openBiggerScreenTrq        = false;
    bool openBiggerScreenMosfetTemp = false;

    // Testing
    std::filesystem::path exportDir;
    std::filesystem::path browsePath;
    char                  pathBuf[512] = {};
    bool                  pathError    = false;

    // Monitor Menu Draw Functions
    void drawActuatorMenu();
    // void drawCanBusInfoMenu(); TODO
    void drawPlotsMenu();
    void drawLiveValuesMenu();
    void drawRecordDataMenu();
    void drawLogCliMenu();

    void drawRecordingButtons();
    void drawExportButtons();

    bool drawFolderBrowserPopup(const char* popupId, std::filesystem::path& result);

    // Draw Plots
    bool                      plotHidden[20] = {};  // TODO MAX_ACTUATORS
    static constexpr float    WINDOW_SECONDS = 60.0f;
    static constexpr uint32_t AVG_SAMPLES    = 20;
    static constexpr uint32_t STEP_SAMPLES   = 5;

    void drawDevicePlot(PlotSignal_E signal, const char* plotId, const char* yLabel);

    void drawVelocityPlots()
    {
        drawDevicePlot(PlotSignal_E::VELOCITY, "##VelocityPlot", "Velocity [rad/s]");
    }
    void drawPositionPlots()
    {
        drawDevicePlot(PlotSignal_E::POSITION, "##PositionPlot", "Position [rad]");
    }
    void drawTorquePlots()
    {
        drawDevicePlot(PlotSignal_E::TORQUE, "##TorquePlot", "Torque [Nm]");
    }
    void drawMosfetTempPlots()
    {
        drawDevicePlot(PlotSignal_E::MOSFET_TEMP, "##MosfetTempPlot", "T MOSFET [C]");
    }

    // Help functions
    void                  refreshMDStatus();
    void                  cellFloat(float v, const char* fmt);
    void                  setBrowsePath(const std::filesystem::path& path);
    void                  plotHelper();
    std::filesystem::path defaultExportDir();
};