#pragma once
#include "LogCapture.hpp"
#include "MD.hpp"
#include "candle.hpp"
#include "imgui.h"
#include "mab_types.hpp"
#include <chrono>
#include <memory>
#include <mutex>
#include <atomic>
#include <string>
#include <vector>
#include <cmath>

enum class PlotSignal_E
{
    VELOCITY,
    POSITION,
    TORQUE,
    MOSFET_TEMP
};

struct DevicePlot_S
{
    static const uint32_t SIZE = 20000;

    mab::canId_t          id = 0;
    std::atomic<uint32_t> writeData{0};

    float time[SIZE];
    float velocity[SIZE];
    float position[SIZE];
    float torque[SIZE];
    float mosfetTemp[SIZE];

    const float* signal(PlotSignal_E s) const
    {
        switch (s)
        {
            case PlotSignal_E::VELOCITY:
                return velocity;
            case PlotSignal_E::POSITION:
                return position;
            case PlotSignal_E::TORQUE:
                return torque;
            case PlotSignal_E::MOSFET_TEMP:
                return mosfetTemp;
        }
        return velocity;
    }
};

struct MDStatus_S
{
    mab::canId_t id;
    float        position        = NAN;
    float        velocity        = NAN;
    float        torque          = NAN;
    float        motorTemp       = NAN;
    float        driverTemp      = NAN;
    bool         quickStatusIsOK = false;
    bool         valid           = false;
};

struct RecordSample_S
{
    double       time = NAN;
    mab::canId_t id;
    uint8_t      candleIndex = 0;
    float        position    = NAN;
    float        velocity    = NAN;
    float        torque      = NAN;
    float        mosfetTemp  = NAN;
};

struct MDGroup_S
{
    std::string               groupName;
    std::vector<mab::canId_t> mdIds;
    bool                      isSelected = false;
};

/* WARNING
    When adding new block type in CodeBlockType_E remember about:
    const char* blockNames in TestScript.hpp
    CodeGroupType_E blockGroup in TestScript.hpp
*/

enum CodeBlockType_E
{
    MOVE_TO_POSITION,  // 0
    MOVE_VELOCITY,     // 1
    MOVE_TORQUE,       // 2
    REPEAT_N_TIMES,    // 3
    REPEAT_END,        // 4
    WAIT,              // 5
    ADD_MDS,           // 6
    SET_MODE,          // 7
    SET_GAINS,         // 8
    REPEAT_FOR_TIME,   // 9
    COUNT
};

struct Task_S
{
    static const int MAX_TASKS = 256;

    CodeBlockType_E type;
    MDGroup_S       group;

    std::vector<mab::canId_t> mdIds;
    mab::canId_t              id;

    std::vector<std::string> groupNames;

    // Wait time
    float waitTime;  // used also for repeat for n seconds

    // SETTER PARAMETERS
    mab::MdMode_E setMode;
    float         setKp;
    float         setKi;
    float         setKd;

    // MOVE PARAMETERS
    float movePosition;
    float moveVelocity;
    float moveTorque;

    float setWindowPosition;
    float setWindowVelocity;

    // Repeat
    bool oneUseParamSet = false;

    int repeatNumber = 1;
    int jumpTo       = -1;
    int loopsLeft    = 0;

    std::chrono::steady_clock::time_point forNSecondsLoopStart;
};

struct Diagnostics_S
{
    // Firmware
    mab::version_ut fwVersion  = {{0, 0, 0, 0}};
    std::string     commitHash = "NONE";
    std::string     buildDate  = "Unknown";

    // Driver
    bool        legacyDriver    = false;
    std::string driverType      = "Unknown";
    std::string batch           = "NONE";
    std::string manufactured    = "NONE";
    float       shuntResistance = 0.0f;
    std::string gpioModeON      = "OFF";

    // CAN
    int baudRate   = 0;
    int canTimeout = 0;

    // Actuator
    int polePairs           = 0;
    int torqueBandwidth     = 0;
    int maxMotorTemperature = 0;

    float gearRatio  = 0.0f;
    float Kt         = 0.0f;
    float KV         = 0.0f;
    float R          = 0.0f;
    float L          = 0.0f;
    float maxCurrent = 0.0f;

    std::string calibrationMode = "NONE";

    // MAIN encoder
    std::string mainEncoder = "NONE";

    // Auxilary encoder
    std::string auxEncoder         = "NONE";
    std::string auxCalibrationMode = "NONE";
    std::string auxOperationMode   = "NONE";
    float       auxPosition        = 0.0f;
    float       auxVelocity        = 0.0f;
    bool        auxEncoderPresent  = true;

    // Motion
    float maxTorque       = 0.0f;
    float maxAcceleration = 0.0f;
    float maxDeceleration = 0.0f;
    float maxVelocity     = 0.0f;
    float posLimitMin     = 0.0f;
    float posLimitMax     = 0.0f;
    bool  positionLimitOn = false;
};

struct StatusInfo_S
{
    uint32_t    info       = 0;
    std::string statusName = "NONE";
    int         level      = 0;
    bool        available  = true;
};

struct ErrorsInfo_S
{
    bool         auxEncoderPresent;
    StatusInfo_S mainEncoder;
    StatusInfo_S auxEncoder;
    StatusInfo_S calibration;
    StatusInfo_S bridge;
    StatusInfo_S hardware;
    StatusInfo_S communication;
    StatusInfo_S motion;
    StatusInfo_S misc;
    StatusInfo_S config;
};

struct globalMemory_S
{
    std::atomic<bool> estopButtonPressed{false};

    std::atomic<bool>           recording{false};
    std::atomic<bool>           recordDuringTest{false};
    std::atomic<bool>           recordDuringScriptTest{false};
    std::atomic<uint64_t>       recSamplesWritten{0};
    std::mutex                  recMtx;
    std::vector<RecordSample_S> recPending;

    std::chrono::steady_clock::time_point recordStartTime;
    int                                   autoRecordCount = 0;
    bool                                  startedByTest   = false;

    std::vector<std::string> candleSerials;
    std::mutex               usbMtx;
    std::string              serialToOpen;

    std::shared_ptr<LogBuffer> loggerCli = std::make_shared<LogBuffer>();
};

struct commonMemory_S
{
    enum class busType_E
    {
        USB,
        SPI,
        UNKNOWN
    };
    busType_E busType;

    const char* busTypeToString(busType_E type)
    {
        switch (type)
        {
            case busType_E::USB:
                return "USB";
            case busType_E::SPI:
                return "SPI";
            case busType_E::UNKNOWN:
                return "UNKNOWN";
            default:
                return "UNKNOWN";
        }
    }

    const char* baudrateToString(mab::CANdleDatarate_E type)
    {
        switch (type)
        {
            case mab::CANdleDatarate_E::CAN_DATARATE_1M:
                return "1 Mbps";
            case mab::CANdleDatarate_E::CAN_DATARATE_2M:
                return "2 Mbps";
            case mab::CANdleDatarate_E::CAN_DATARATE_5M:
                return "5 Mbps";
            case mab::CANdleDatarate_E::CAN_DATARATE_8M:
                return "8 Mbps";
            default:
                return "-";
        }
    }

    std::atomic<int> actual_thread_hz{0};
    std::mutex       mtx;
    float            targetVelocity     = 0.0f;
    float            targetPosition     = 0.0f;
    float            targetTorque       = 0.0f;
    float            targetAcceleration = 0.0f;
    float            targetDeceleration = 0.0f;

    std::string errorMessage            = "No CANdle connected - select one in Bus & Actuators";
    std::string errorQuickStatusMessage = "No errors";
    std::string errorEncoderStatusMessage;
    std::string errorHardwareStatusMessage;
    std::string errorBridgeStatusMessage;
    std::string errorMotionStatusMessage;
    std::string errorCommunicationStatusMessage;

    // TUNING GAINS
    float Kp_vel          = 0.0f;
    float Ki_vel          = 0.0f;
    float Kd_vel          = 0.0f;
    float integralMax_vel = 0.0f;

    float Kp_pos          = 0.0f;
    float Ki_pos          = 0.0f;
    float Kd_pos          = 0.0f;
    float integralMax_pos = 0.0f;

    float Kp_imp = 0.0f;
    float Kd_imp = 0.0f;

    // MAXIMUM VALUES
    float maxVelocityClamp     = 0.0f;
    float maxPositionClamp     = 0.0f;
    float minPositionClamp     = 0.0f;
    float maxTorqueClamp       = 0.0f;
    float maxAccelerationClamp = 0.0f;
    float maxDecelerationClamp = 0.0f;

    float positionWindowSlider = 0.0f;
    float positionWindow       = 0.1f;
    float velocityWindowSlider = 0.0f;
    float velocityWindow       = 0.5f;

    float Kp_velSlider          = 0.0f;
    float Ki_velSlider          = 0.0f;
    float Kd_velSlider          = 0.0f;
    float integralMax_velSlider = 0.0f;

    float Kp_posSlider          = 0.0f;
    float Ki_posSlider          = 0.0f;
    float Kd_posSlider          = 0.0f;
    float integralMax_posSlider = 0.0f;

    float Kp_impSlider = 0.0f;
    float Kd_impSlider = 0.0f;

    float targetVelocitySlider     = 0.0f;
    float targetPositionSlider     = 0.0f;
    float targetTorqueSlider       = 0.0f;
    float targetAccelerationSlider = 0.0f;
    float targetDecelerationSlider = 0.0f;

    // MAB
    std::atomic<mab::MdMode_E> currentMode{mab::MdMode_E::IDLE};
    std::vector<MDStatus_S>    mdStatus;
    std::vector<MDGroup_S>     MDGroups;
    std::string                chosenSerial               = "";
    mab::canId_t               chosenID                   = 0;
    mab::canId_t               selectedMDForDiagnosticsID = 0;
    mab::CANdleDatarate_E      candleDatarate;

    // Diagnostics
    Diagnostics_S diagnostics_S;
    ErrorsInfo_S  errorInfo_s;

    // Task handling
    Task_S scriptTasks[Task_S::MAX_TASKS];
    int    scriptTaskCounter;
    int    currentTask = 0;

    // Logic
    std::atomic<bool> testStarted{false};
    std::atomic<bool> instructionStarted{false};
    std::atomic<bool> instructionStopped{false};

    std::atomic<bool> buttonDiscoverMdPressed{false};
    std::atomic<bool> buttonCancelDiscoverMDPressed{false};
    std::atomic<bool> buttonSelectMdPressed{false};
    std::atomic<bool> buttonSelectMDForDiagnosticsPressed{false};
    std::atomic<bool> buttonManualTestPressed{false};
    std::atomic<bool> buttonAutomaticTestPressed{false};
    std::atomic<bool> buttonClearErrorsPressed{false};
    std::atomic<bool> buttonClearErrorsDiagnosedPressed{false};
    std::atomic<bool> buttonSavePressed{false};

    std::atomic<bool> updateParametersTest{false};
    std::atomic<bool> selectedMD{false};
    std::atomic<bool> selectedMode{false};
    std::atomic<bool> selectedCandle{false};
    std::atomic<bool> testOngoing{false};
    std::atomic<bool> instructionOngoing{false};
    std::atomic<bool> candleAvailable{false};
    std::atomic<bool> updatedVersion{true};
    std::atomic<bool> discoverOngoing{false};

    // Errors
    std::atomic<bool> errorOccurred{false};
    std::atomic<bool> errorConnectionOccurred{true};
    std::atomic<bool> errorQuickStatusOccurred{false};
    std::atomic<bool> errorEncoderOccurred{false};
    std::atomic<bool> errorHardwareOccurred{false};
    std::atomic<bool> errorBridgeOccurred{false};
    std::atomic<bool> errorMotionOccurred{false};
    std::atomic<bool> errorCommunicationOccurred{false};

    // Plots
    static const uint32_t PLOT_BUFFER_SIZE = 100000;
    static const int      MAX_DEVICES      = 20;

    DevicePlot_S          devicePlots[MAX_DEVICES];
    std::atomic<int>      devicePlotsCount{0};
    std::atomic<uint32_t> plotWriteData{0};

    float plotTime[PLOT_BUFFER_SIZE];
    float plotVelocity[PLOT_BUFFER_SIZE];
    float plotPosition[PLOT_BUFFER_SIZE];
    float plotTorque[PLOT_BUFFER_SIZE];
    float plotTargetVelocity[PLOT_BUFFER_SIZE];
    float plotTargetPosition[PLOT_BUFFER_SIZE];
    float plotTargetTorque[PLOT_BUFFER_SIZE];

    float guiElapsedTime = 0.0f;

    uint32_t offset   = 0;
    uint32_t readData = 0;

    float minVel = 0.0f, maxVel = 0.0f;
    float minPos = 0.0f, maxPos = 0.0f;
    float minTrq = 0.0f, maxTrq = 0.0f;

    void reset()
    {
        offset = 0;
        maxVel = 0.0f;
        minVel = 0.0f;
        maxTrq = 0.0f;
        minTrq = 0.0f;
        maxPos = 0.0f;
        minPos = 0.0f;

        plotWriteData.store(0, std::memory_order_release);

        for (uint32_t i = 0; i < PLOT_BUFFER_SIZE; ++i)
        {
            plotTime[i]           = 0.0f;
            plotVelocity[i]       = 0.0f;
            plotPosition[i]       = 0.0f;
            plotTorque[i]         = 0.0f;
            plotTargetVelocity[i] = 0.0f;
            plotTargetPosition[i] = 0.0f;
            plotTargetTorque[i]   = 0.0f;
        }
    }

    // Plots for MonitorMenu
    void setupDevicePlots(const std::vector<MDStatus_S>& statuses)
    {
        devicePlotsCount.store(0, std::memory_order_release);

        const int count = std::min(static_cast<int>(statuses.size()), MAX_DEVICES);
        for (int i = 0; i < count; ++i)
        {
            devicePlots[i].id = statuses[i].id;
            devicePlots[i].writeData.store(0, std::memory_order_release);
        }

        devicePlotsCount.store(count, std::memory_order_release);
    }
};