#pragma once
#include <chrono>
#include <memory>
#include <vector>

#include "commonMemory.hpp"
#include "MD.hpp"
#include "mab_types.hpp"

class HardwareThread
{
  public:
    HardwareThread(std::shared_ptr<commonMemory_S> commonMemory,
                   std::shared_ptr<globalMemory_S> globalMemory,
                   uint8_t                         candleIndex);

    void init();
    void candleLoop(std::atomic<bool>& isRunning);

  private:
    std::shared_ptr<commonMemory_S> m_data;
    std::shared_ptr<globalMemory_S> m_global;
    uint8_t                         m_candleIndex;

    mab::Candle*                          candle = nullptr;
    std::vector<std::unique_ptr<mab::MD>> mds;
    std::vector<MDStatus_S>               mdStatusLocal;
    std::vector<std::string>              serials;

    mab::MDStatus statuses;
    mab::canId_t  chosenID;
    std::string   selectedCandleSerial;

    void disconnectCandle();

    // ID config
    const mab::canId_t MAX_VALID_ID        = 0x7FF;
    const int          MAX_CONNECT_RETRIES = 100;
    const int          DISCOVER_STEP       = 5;
    mab::canId_t       min                 = 0;

    // Timers
    const std::chrono::microseconds            dt = std::chrono::microseconds(1000);
    static constexpr std::chrono::milliseconds STATUS_PERIOD{100};
    static constexpr std::chrono::milliseconds SLOW_PERIOD{100};
    long                                       MD_TIMEOUT = 4000;
    std::chrono::steady_clock::time_point      lastStatusTime;
    std::chrono::steady_clock::time_point      nextMoveToPositionStatusCheck;
    std::chrono::steady_clock::time_point      moveToPositionStartTime;
    std::chrono::steady_clock::time_point      monitorStartTime = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point      lastSlowTime{};

    std::map<mab::canId_t, std::chrono::time_point<std::chrono::steady_clock>> errorStartTimes;

    int   timeoutCounter = 0;
    float beginStepTime  = 0.025f;

    // Logic
    bool mdListChanged = true;

    // Status Check
    mab::MD::Error_t communicationCheck(mab::MD& md);
    bool             quickStatusOk(uint16_t quickStatus);
    void             checkConnectionStatus(mab::MD& md, mab::canId_t chosenID);
    void             checkQuickStatus(mab::MD& md);
    void             getDiagnostics(mab::canId_t id);
    void             getErrorInfo(mab::canId_t id);

    // Live Values
    float readDriverTemp(mab::MD& md);
    void  copyLiveValues(mab::MD& md, MDStatus_S& status);
    bool  readLiveValues(mab::MD& md, MDStatus_S& status);

    // MD Helpers
    bool     previousEstopPressed = false;
    mab::MD* findMD(mab::canId_t id);
    void     testMD(mab::MD& md);

    // Handling Parameters
    void downloadParameters(mab::MD& md);
    void updateVelParameters();
    void updatePosParameters();
    void updateImpParameters();

    // Block Script Handling
    std::vector<mab::MD*> addedMdsInBlockScript;
    mab::MdMode_E         addedMode;
    Task_S                localTasks[Task_S::MAX_TASKS];

    std::chrono::steady_clock::time_point waitEndTime;
    std::chrono::steady_clock::time_point nextStopCheck;

    int localTaskCounter = 0;
    int tempTaskCounter  = 0;

    bool scriptRunning = false;
    bool taskStarted   = false;
    bool waitForStop   = false;

    bool isTaskDone(Task_S& task);
    int  nextTask(int index);
    void startTask(Task_S& task);
    void stopScript();
    void updateScript();

    // Helpers
    bool isVersionAtLeast(mab::version_ut fwVersion, int major, int minor, int rev)
    {
        if (fwVersion.s.major < major || fwVersion.s.minor < minor || fwVersion.s.revision < rev)
            return false;
        return true;
    }
    const char* errorToString(mab::candleTypes::Error_t error);
};