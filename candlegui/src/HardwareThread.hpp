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
    HardwareThread(std::shared_ptr<commonMemory_S> commonMemory);

    void init();

    void candleLoop(std::atomic<bool>& isRunning);

  private:
    std::shared_ptr<commonMemory_S> m_data;

    mab::Candle*                          candle = nullptr;
    std::vector<std::unique_ptr<mab::MD>> mds;
    std::vector<MDStatus_S>               mdStatusLocal;

    mab::MDStatus statuses;
    mab::canId_t  chosenID;

    // Instruction handling
    std::vector<mab::MD*> addedMds;
    mab::MdMode_E         addedMode;
    Task_S                localTasks[Task_S::MAX_TASKS];
    int                   localTaskCounter = 0;
    int                   tempTaskCounter  = 0;
    bool                  scriptRunning    = false;
    bool                  taskStarted      = false;

    std::chrono::steady_clock::time_point waitEndTime;

    void stopScript();
    void updateScript();
    void startTask(Task_S& task);
    bool isTaskDone(Task_S& task);
    int  nextTask(int index);

    // ID config
    const mab::canId_t MAX_VALID_ID        = 0x7FF;
    const int          MAX_CONNECT_RETRIES = 100;
    mab::canId_t       min                 = 0;
    mab::canId_t       max                 = 100;

    // Timers
    static constexpr std::chrono::milliseconds STATUS_PERIOD{100};
    static constexpr std::chrono::milliseconds SLOW_PERIOD{100};
    std::chrono::steady_clock::time_point      lastStatusTime{};
    std::chrono::steady_clock::time_point      nextMoveToPositionStatusCheck;
    std::chrono::steady_clock::time_point      moveToPositionStartTime;
    std::chrono::steady_clock::time_point      monitorStartTime = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point      lastSlowTime{};
    inline static std::map<mab::canId_t, std::chrono::time_point<std::chrono::steady_clock>>
          errorStartTimes;
    int   timeoutCounter = 0;
    long  md_timeout     = 4000;
    float beginStepTime  = 0.025f;

    bool                                  waitForStop = false;
    std::chrono::steady_clock::time_point nextStopCheck{};

    // Logic
    bool mdListChanged = true;
    bool quickStatusOk(uint16_t raw);

    mab::MD::Error_t communicationCheck(mab::MD& md);

    float readDriverTemp(mab::MD& md);
    void  copyLiveValues(mab::MD& md, MDStatus_S& status);
    bool  readLiveValues(mab::MD& md, MDStatus_S& status);

    mab::MD* findMD(mab::canId_t id);
    void     testMD(mab::MD& md);
    void     getDiagnostics(mab::canId_t id);
    void     getErrorInfo(mab::canId_t id);
    void     checkConnectionStatus(mab::MD& md, mab::canId_t chosenID);
    void     checkQuickStatus(mab::MD& md);
    void     downloadParameters(mab::MD& md);

    void updateVelParameters();
    void updatePosParameters();
    void updateImpParameters();

    bool isVersionAtLeast(mab::version_ut fwVersion, int major, int minor, int rev)
    {
        if (fwVersion.s.major < major || fwVersion.s.minor < minor || fwVersion.s.revision < rev)
            return false;
        return true;
    }

    const char* errorToString(mab::candleTypes::Error_t error);
};