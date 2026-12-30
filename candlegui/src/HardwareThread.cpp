#include "HardwareThread.hpp"
#include <chrono>
#include <cstring>
#include <iostream>
#include <memory>
#include <mutex>
#include "MD.hpp"
#include "commonMemory.hpp"
#include "mab_types.hpp"

HardwareThread::HardwareThread(std::shared_ptr<commonMemory_S> commonMemory,
                               std::shared_ptr<globalMemory_S> globalMemory,
                               uint8_t                         candleIndex)
    : m_data(commonMemory), m_global(globalMemory), m_candleIndex(candleIndex)

{
}

void HardwareThread::disconnectCandle()
{
    std::lock_guard<std::mutex> lock(m_data->mtx);
    m_data->testStarted     = false;
    m_data->testOngoing     = false;
    m_data->candleAvailable = false;
    stopScript();
    addedMdsInBlockScript.clear();
    mds.clear();
    mdStatusLocal.clear();
    m_data->mdStatus.clear();
    m_data->devicePlotsCount.store(0, std::memory_order_release);
    m_data->discoverOngoing = false;
    m_data->selectedMD      = false;

    timeoutCounter = 0;

    m_data->errorMessage            = "CANdle Disconnected";
    m_data->errorConnectionOccurred = true;

    {
        std::lock_guard<std::mutex> usbLock(m_global->usbMtx);
        mab::detachCandle(candle);
    }

    candle = nullptr;
}

/*

Status check

*/

mab::MD::Error_t HardwareThread::communicationCheck(mab::MD& md)
{
    mab::MD::Error_t err = md.readRegisters(md.m_mdRegisters.communicationStatus);

    return err;
}

bool HardwareThread::quickStatusOk(uint16_t quickStatus)
{
    mab::MDStatus::decode(quickStatus, statuses.quickStatus);

    for (const auto& [bit, status] : statuses.quickStatus)
    {
        if (bit == mab::MDStatus::QuickStatusBits::TargetPositionReached)
            continue;
        if (status.isSet())
            return false;
    }
    return true;
}

void HardwareThread::checkConnectionStatus(mab::MD& md, mab::canId_t chosenID)
{
    bool selectedMD      = m_data->selectedMD;
    bool discoverOngoing = m_data->discoverOngoing;

    std::lock_guard<std::mutex> lock(m_data->mtx);

    m_data->errorConnectionOccurred = false;

    if (discoverOngoing)
    {
        m_data->errorMessage            = "Discover ongoing";
        m_data->errorConnectionOccurred = true;
    }

    else if (selectedMD)
    {
        m_data->errorMessage            = "Connected to MD" + std::to_string(chosenID);
        m_data->errorConnectionOccurred = false;
    }

    else
    {
        m_data->errorMessage = "CANdle Connected";
    }
}

void HardwareThread::checkQuickStatus(mab::MD& md)
{
    mab::MD::Error_t error = md.readRegisters(md.m_mdRegisters.quickStatus,
                                              md.m_mdRegisters.mainEncoderStatus,
                                              md.m_mdRegisters.hardwareStatus,
                                              md.m_mdRegisters.bridgeStatus,
                                              md.m_mdRegisters.motionStatus,
                                              md.m_mdRegisters.communicationStatus);

    std::lock_guard<std::mutex> lock(m_data->mtx);
    if (error != mab::MD::Error_t::OK)
    {
        m_data->errorQuickStatusOccurred = true;
        m_data->errorQuickStatusMessage  = "Status read failed";
        return;
    }

    mab::MDStatus::decode(md.m_mdRegisters.quickStatus.value, statuses.quickStatus);

    bool anyError = false;

    m_data->errorQuickStatusOccurred   = false;
    m_data->errorEncoderOccurred       = false;
    m_data->errorHardwareOccurred      = false;
    m_data->errorBridgeOccurred        = false;
    m_data->errorMotionOccurred        = false;
    m_data->errorCommunicationOccurred = false;
    m_data->errorQuickStatusMessage    = "No errors";

    for (const auto& [bit, status] : statuses.quickStatus)
    {
        if (!status.isSet())
        {
            continue;
        }
        if (bit == mab::MDStatus::QuickStatusBits::TargetPositionReached)
        {
            continue;
        }

        m_data->currentMode                = mab::MdMode_E::IDLE;
        m_data->testStarted                = false;
        m_data->buttonAutomaticTestPressed = false;
        anyError                           = true;
        m_data->errorQuickStatusOccurred   = true;
        m_data->errorQuickStatusMessage    = "ERROR";

        switch (bit)
        {
            case mab::MDStatus::QuickStatusBits::MosfetBridgeStatus:
                mab::MDStatus::decode(md.m_mdRegisters.bridgeStatus.value, statuses.bridgeStatus);
                for (const auto& [bridgeBit, bridgeStatus] : statuses.bridgeStatus)
                {
                    if (bridgeStatus.isSet())
                    {
                        m_data->errorBridgeStatusMessage = bridgeStatus.name;
                        m_data->errorBridgeOccurred      = true;
                    }
                }
                break;
            case mab::MDStatus::QuickStatusBits::MainEncoderStatus:
            case mab::MDStatus::QuickStatusBits::OutputEncoderStatus:
            case mab::MDStatus::QuickStatusBits::CalibrationEncoderStatus:
                mab::MDStatus::decode(md.m_mdRegisters.mainEncoderStatus.value,
                                      statuses.encoderStatus);
                for (const auto& [encBit, encStatus] : statuses.encoderStatus)
                {
                    if (encStatus.isSet())
                    {
                        m_data->errorEncoderStatusMessage = encStatus.name;
                        m_data->errorEncoderOccurred      = true;
                    }
                }
                break;
            case mab::MDStatus::QuickStatusBits::HardwareStatus:
                mab::MDStatus::decode(md.m_mdRegisters.hardwareStatus.value,
                                      statuses.hardwareStatus);
                for (const auto& [hwBit, hwStatus] : statuses.hardwareStatus)
                {
                    if (hwStatus.isSet())
                    {
                        m_data->errorHardwareStatusMessage = hwStatus.name;
                        m_data->errorHardwareOccurred      = true;
                    }
                }
                break;
            case mab::MDStatus::QuickStatusBits::MotionStatus:
                mab::MDStatus::decode(md.m_mdRegisters.motionStatus.value, statuses.motionStatus);
                for (const auto& [motionBit, motionStatus] : statuses.motionStatus)
                {
                    if (motionStatus.isSet())
                    {
                        m_data->errorMotionStatusMessage = motionStatus.name;
                        m_data->errorMotionOccurred      = true;
                    }
                }
                break;
            case mab::MDStatus::QuickStatusBits::CommunicationStatus:
                mab::MDStatus::decode(md.m_mdRegisters.communicationStatus.value,
                                      statuses.communicationStatus);
                for (const auto& [commBit, commStatus] : statuses.communicationStatus)
                {
                    if (commStatus.isSet())
                    {
                        m_data->errorCommunicationStatusMessage = commStatus.name;
                        m_data->errorCommunicationOccurred      = true;
                    }
                }
                break;
            default:
                break;
        }
    }
    m_data->errorOccurred = anyError;
}

void HardwareThread::getDiagnostics(mab::canId_t id)
{
    mab::MD* md = findMD(id);
    if (md == nullptr)
        return;

    mab::MDRegisters_S readableRegisters;

    md->setLogLevel(Logger::LogLevel_E::SILENT);
    auto readReadableRegs = [&](auto& reg)
    {
        if (reg.m_accessLevel == mab::RegisterAccessLevel_E::WO)
            return;

        md->readRegisterWithExtResponse(reg);
    };

    readableRegisters.forEachRegister(readReadableRegs);
    md->setLogLevel(Logger::LogLevel_E::ERROR_);

    if (readableRegisters.firmwareVersion.value == 0)
        return;

    std::string date =
        mab::MDBuildDateValue_S::toReadable(readableRegisters.buildDate.value).value_or("Unknown");
    std::string legacy =
        mab::MDLegacyHwVersion_S::toReadable(readableRegisters.legacyHardwareVersion.value)
            .value_or("Unknown");
    std::string gpioMode        = mab::MDUserGpioConfigurationValue_S::toReadable(
                                      readableRegisters.userGpioConfiguration.value)
                                      .value_or("OFF");
    std::string calibrationMode = mab::MDMainEncoderCalibrationModeValue_S::toReadable(
                                      readableRegisters.motorCalibrationMode.value)
                                      .value_or("Unknown");
    std::string mainEncoder     = "NONE";
    std::string auxEncoder =
        mab::MDAuxEncoderValue_S::toReadable(readableRegisters.auxEncoder.value)
            .value_or("Unknown");

    bool auxAsMain = readableRegisters.auxEncoder.value != 0 &&
                     readableRegisters.auxEncoderMode.value ==
                         (u8)mab::MDAuxEncoderModeValue_S::toNumeric("MAIN").value();

    std::lock_guard<std::mutex> lock(m_data->mtx);

    m_data->diagnostics_S             = {};
    m_data->diagnostics_S.fwVersion.i = readableRegisters.firmwareVersion.value;
    m_data->diagnostics_S.commitHash  = readableRegisters.commitHash.value;
    m_data->diagnostics_S.buildDate   = date;

    if (isVersionAtLeast(m_data->diagnostics_S.fwVersion, 3, 0, 0))
    {
        std::string rev =
            mab::MDDeviceRev_S::toReadable(readableRegisters.hardwareRev.value).value_or("Unknown");

        m_data->diagnostics_S.legacyDriver = false;

        m_data->diagnostics_S.driverType =
            std::string(
                mab::deviceTypeToCstring((mab::deviceType_E)readableRegisters.hardwareType.value)) +
            "_" + rev + "_" + legacy;

        m_data->diagnostics_S.batch = readableRegisters.productionBatch.value;

        std::string manufactured = readableRegisters.productionDate.value;
        if (manufactured.size() >= 6)
            manufactured.insert(4, ".").insert(2, ".");
        else
            manufactured = "NONE";
        m_data->diagnostics_S.manufactured = manufactured;
        mainEncoder = mab::MDAuxEncoderValue_S::toReadable(readableRegisters.mainEncoder.value)
                          .value_or("UNKNOWN");
    }
    else
    {
        m_data->diagnostics_S.legacyDriver = true;
        m_data->diagnostics_S.driverType   = legacy;
        m_data->diagnostics_S.batch        = "NONE";
        m_data->diagnostics_S.manufactured = "NONE";

        mainEncoder =
            (readableRegisters.mainEncoder.value == 0
                 ? (auxAsMain ? "Aux as MAIN" : "ONBOARD")
                 : mab::MDAuxEncoderValue_S::toReadable(readableRegisters.mainEncoder.value)
                       .value_or("Onboard or Legacy Aux in MAIN mode"));
    }

    // Driver
    m_data->diagnostics_S.shuntResistance = readableRegisters.shuntResistance.value * 1000.f;
    m_data->diagnostics_S.gpioModeON      = gpioMode;

    // CAN
    m_data->diagnostics_S.baudRate   = readableRegisters.canBaudrate.value / 1000000;
    m_data->diagnostics_S.canTimeout = readableRegisters.canWatchdog.value;

    // Actuator
    m_data->diagnostics_S.gearRatio           = readableRegisters.motorGearRatio.value;
    m_data->diagnostics_S.polePairs           = readableRegisters.motorPolePairs.value;
    m_data->diagnostics_S.Kt                  = readableRegisters.motorKt.value;
    m_data->diagnostics_S.KV                  = readableRegisters.motorKV.value;
    m_data->diagnostics_S.R                   = readableRegisters.motorResistance.value;
    m_data->diagnostics_S.L                   = readableRegisters.motorInductance.value;
    m_data->diagnostics_S.torqueBandwidth     = readableRegisters.motorTorqueBandwidth.value;
    m_data->diagnostics_S.maxCurrent          = readableRegisters.motorIMax.value;
    m_data->diagnostics_S.maxMotorTemperature = readableRegisters.motorShutdownTemp.value;
    m_data->diagnostics_S.calibrationMode     = calibrationMode;

    // Main encoder
    m_data->diagnostics_S.mainEncoder = mainEncoder;

    // Auxilary encoder
    m_data->diagnostics_S.auxEncoder = auxEncoder;
    if (readableRegisters.auxEncoder.value != 0)
    {
        m_data->diagnostics_S.auxEncoderPresent = true;
        m_data->diagnostics_S.auxCalibrationMode =
            mab::MDAuxEncoderCalibrationModeValue_S::toReadable(
                readableRegisters.auxEncoderCalibrationMode.value)
                .value_or("Unknown");
        m_data->diagnostics_S.auxOperationMode =
            mab::MDAuxEncoderModeValue_S::toReadable(readableRegisters.auxEncoderMode.value)
                .value_or("Unknown");

        if (!auxAsMain)
        {
            m_data->diagnostics_S.auxPosition = readableRegisters.auxEncoderPosition.value;
            m_data->diagnostics_S.auxVelocity = readableRegisters.auxEncoderVelocity.value;
        }
    }
    else
    {
        m_data->diagnostics_S.auxEncoderPresent = false;
    }

    // Motion
    m_data->diagnostics_S.maxTorque       = readableRegisters.maxTorque.value;
    m_data->diagnostics_S.maxAcceleration = readableRegisters.maxAcceleration.value;
    m_data->diagnostics_S.maxDeceleration = readableRegisters.maxDeceleration.value;
    m_data->diagnostics_S.maxVelocity     = readableRegisters.maxVelocity.value;
    if (readableRegisters.positionLimitMin.value == 0.f &&
        readableRegisters.positionLimitMax.value == 0.f)
        m_data->diagnostics_S.positionLimitOn = false;
    else
    {
        m_data->diagnostics_S.posLimitMin     = readableRegisters.positionLimitMin.value;
        m_data->diagnostics_S.posLimitMax     = readableRegisters.positionLimitMax.value;
        m_data->diagnostics_S.positionLimitOn = true;
    }
}

void HardwareThread::getErrorInfo(mab::canId_t id)
{
    mab::MD* md = findMD(id);
    if (md == nullptr)
        return;

    mab::MDRegisters_S& regs = md->m_mdRegisters;

    auto status = [](const auto& result, const auto& reg) -> StatusInfo_S
    {
        StatusInfo_S statusInfo;

        if (result.second != mab::MD::Error_t::OK)
        {
            statusInfo.level      = 2;
            statusInfo.statusName = "Read failed";
            return statusInfo;
        }

        statusInfo.info = reg.value;

        std::string flags;
        for (const auto& [key, item] : result.first)
        {
            if (!item.isSet())
                continue;
            if (!flags.empty())
                flags += ", ";
            flags += item.name;
            statusInfo.level = item.isError ? 2 : std::max(statusInfo.level, 1);
        }

        statusInfo.statusName = flags.empty() ? "OK" : "Set flags: " + flags;
        return statusInfo;
    };

    mab::version_ut firmware;
    {
        std::lock_guard<std::mutex> lock(m_data->mtx);
        firmware = m_data->diagnostics_S.fwVersion;
    }
    bool newFirmware = isVersionAtLeast(firmware, 3, 0, 0);

    md->setLogLevel(Logger::LogLevel_E::SILENT);

    ErrorsInfo_S errors;
    errors.auxEncoderPresent = regs.auxEncoder.value != 0;
    errors.mainEncoder       = status(md->getMainEncoderStatus(), regs.mainEncoderStatus);
    if (errors.auxEncoderPresent)
        errors.auxEncoder = status(md->getOutputEncoderStatus(), regs.auxEncoderStatus);
    errors.calibration   = status(md->getCalibrationStatus(), regs.calibrationStatus);
    errors.bridge        = status(md->getBridgeStatus(), regs.bridgeStatus);
    errors.hardware      = status(md->getHardwareStatus(), regs.hardwareStatus);
    errors.communication = status(md->getCommunicationStatus(), regs.communicationStatus);
    errors.motion        = status(md->getMotionStatus(), regs.motionStatus);

    if (newFirmware)
    {
        errors.misc   = status(md->getMiscStatus(), regs.miscStatus);
        errors.config = status(md->getConfigStatus(), regs.configStatus);
    }
    else
    {
        errors.misc.available   = false;
        errors.config.available = false;
    }

    md->setLogLevel(Logger::LogLevel_E::ERROR_);

    std::lock_guard<std::mutex> lock(m_data->mtx);
    m_data->errorInfo_s = std::move(errors);
}

/*

Live values

*/

float HardwareThread::readDriverTemp(mab::MD& md)
{
    if (md.readRegisters(md.m_mdRegisters.mosfetTemperature) != mab::MD::Error_t::OK)
        return NAN;

    return float(md.m_mdRegisters.mosfetTemperature.value);
}

void HardwareThread::copyLiveValues(mab::MD& md, MDStatus_S& status)
{
    status.position        = float(md.m_mdRegisters.position.value);
    status.velocity        = float(md.m_mdRegisters.velocity.value);
    status.torque          = float(md.m_mdRegisters.torque.value);
    status.motorTemp       = float(md.m_mdRegisters.motorTemperature.value);
    status.driverTemp      = float(md.m_mdRegisters.mosfetTemperature.value);
    status.quickStatusIsOK = quickStatusOk(md.m_mdRegisters.quickStatus.value);
    status.valid           = true;
}

bool HardwareThread::readLiveValues(mab::MD& md, MDStatus_S& status)
{
    if (md.readRegisters(md.m_mdRegisters.position,
                         md.m_mdRegisters.velocity,
                         md.m_mdRegisters.torque,
                         md.m_mdRegisters.motorTemperature,
                         md.m_mdRegisters.mosfetTemperature,
                         md.m_mdRegisters.quickStatus) != mab::MD::Error_t::OK)
        return false;

    copyLiveValues(md, status);
    return true;
}

/*

MD Helpers

*/

mab::MD* HardwareThread::findMD(mab::canId_t id)
{
    for (int i = 0; i < (int)mds.size(); i++)
    {
        if (mds[i]->m_canId == id)
            return mds[i].get();
    }
    return nullptr;
}

void HardwareThread::testMD(mab::MD& md)
{
    switch (m_data->currentMode)
    {
        case mab::MdMode_E::IDLE:
            break;
        case mab::MdMode_E::VELOCITY_PID:
            md.setTargetVelocity(m_data->targetVelocity);
            break;
        case mab::MdMode_E::POSITION_PID:
        case mab::MdMode_E::POSITION_PID_DIRECT:
            md.setTargetPosition(m_data->targetPosition);
            break;
        case mab::MdMode_E::IMPEDANCE:
            md.setTargetPosition(m_data->targetPosition);
            break;
        case mab::MdMode_E::RAW_TORQUE:  // case unused
            md.setTargetTorque(m_data->targetTorque);
            break;
        case mab::MdMode_E::VELOCITY_PROFILE:
            md.setTargetPosition(m_data->targetPosition);
            md.setTargetVelocity(m_data->targetVelocity);
            md.setProfileAcceleration(m_data->targetAcceleration);
            md.setProfileDeceleration(m_data->targetDeceleration);
            break;
        case mab::MdMode_E::POSITION_PROFILE:
            md.setTargetPosition(m_data->targetPosition);
            md.setTargetVelocity(m_data->targetVelocity);
            md.setProfileAcceleration(m_data->targetAcceleration);
            md.setProfileDeceleration(m_data->targetDeceleration);
            break;
        default:
            break;
    }
}

/*

Handling Parameters

*/

void HardwareThread::downloadParameters(mab::MD& md)
{
    mab::MD::Error_t err = md.readRegisters(md.m_mdRegisters.motorImpPidKp,
                                            md.m_mdRegisters.motorImpPidKd,
                                            md.m_mdRegisters.motorVelPidKp,
                                            md.m_mdRegisters.motorVelPidKi,
                                            md.m_mdRegisters.motorVelPidKd,
                                            md.m_mdRegisters.motorPosPidKp,
                                            md.m_mdRegisters.motorPosPidKi,
                                            md.m_mdRegisters.motorPosPidKd,
                                            md.m_mdRegisters.positionWindow,
                                            md.m_mdRegisters.velocityWindow);

    mab::MD::Error_t err2 = md.readRegisters(md.m_mdRegisters.maxVelocity,
                                             md.m_mdRegisters.positionLimitMax,
                                             md.m_mdRegisters.positionLimitMin,
                                             md.m_mdRegisters.maxTorque,
                                             md.m_mdRegisters.maxAcceleration,
                                             md.m_mdRegisters.maxDeceleration,
                                             md.m_mdRegisters.motorVelPidWindup,
                                             md.m_mdRegisters.motorPosPidWindup);

    if (err != mab::MD::Error_t::OK || err2 != mab::MD::Error_t::OK)
    {
        std::cout << "Error reading registers: " << static_cast<uint8_t>(err) << "\n";
    }
    else
    {
        {
            std::lock_guard<std::mutex> lock(m_data->mtx);
            m_data->Kp_vel          = float(md.m_mdRegisters.motorVelPidKp.value);
            m_data->Ki_vel          = float(md.m_mdRegisters.motorVelPidKi.value);
            m_data->Kd_vel          = float(md.m_mdRegisters.motorVelPidKd.value);
            m_data->integralMax_vel = float(md.m_mdRegisters.motorVelPidWindup.value);

            m_data->Kp_pos          = float(md.m_mdRegisters.motorPosPidKp.value);
            m_data->Ki_pos          = float(md.m_mdRegisters.motorPosPidKi.value);
            m_data->Kd_pos          = float(md.m_mdRegisters.motorPosPidKd.value);
            m_data->integralMax_pos = float(md.m_mdRegisters.motorPosPidWindup.value);

            m_data->Kp_imp = float(md.m_mdRegisters.motorImpPidKp.value);
            m_data->Kd_imp = float(md.m_mdRegisters.motorImpPidKd.value);

            m_data->positionWindowSlider = float(md.m_mdRegisters.positionWindow.value);
            m_data->velocityWindowSlider = float(md.m_mdRegisters.velocityWindow.value);

            m_data->maxVelocityClamp     = float(md.m_mdRegisters.maxVelocity.value);
            m_data->maxPositionClamp     = float(md.m_mdRegisters.positionLimitMax.value);
            m_data->minPositionClamp     = float(md.m_mdRegisters.positionLimitMin.value);
            m_data->maxTorqueClamp       = float(md.m_mdRegisters.maxTorque.value);
            m_data->maxAccelerationClamp = float(md.m_mdRegisters.maxAcceleration.value);
            m_data->maxDecelerationClamp = float(md.m_mdRegisters.maxDeceleration.value);
        }

        // Write them on init to sliders
        m_data->Kp_velSlider          = m_data->Kp_vel;
        m_data->Ki_velSlider          = m_data->Ki_vel;
        m_data->Kd_velSlider          = m_data->Kd_vel;
        m_data->integralMax_velSlider = m_data->integralMax_vel;

        m_data->Kp_posSlider          = m_data->Kp_pos;
        m_data->Ki_posSlider          = m_data->Ki_pos;
        m_data->Kd_posSlider          = m_data->Kd_pos;
        m_data->integralMax_posSlider = m_data->integralMax_pos;

        m_data->Kp_impSlider = m_data->Kp_imp;
        m_data->Kd_impSlider = m_data->Kd_imp;
    }
}

void HardwareThread::updateVelParameters()
{
    m_data->Kp_vel          = m_data->Kp_velSlider;
    m_data->Ki_vel          = m_data->Ki_velSlider;
    m_data->Kd_vel          = m_data->Kd_velSlider;
    m_data->integralMax_vel = m_data->integralMax_velSlider;
    m_data->velocityWindow  = m_data->velocityWindowSlider;
}

void HardwareThread::updatePosParameters()
{
    m_data->Kp_pos          = m_data->Kp_posSlider;
    m_data->Ki_pos          = m_data->Ki_posSlider;
    m_data->Kd_pos          = m_data->Kd_posSlider;
    m_data->integralMax_pos = m_data->integralMax_posSlider;
    m_data->positionWindow  = m_data->positionWindowSlider;
}

void HardwareThread::updateImpParameters()
{
    m_data->Kp_imp = m_data->Kp_impSlider;
    m_data->Kd_imp = m_data->Kd_impSlider;
}

/*

Block Script Handling

*/

bool HardwareThread::isTaskDone(Task_S& task)
{
    switch (task.type)
    {
        case CodeBlockType_E::WAIT:
            return std::chrono::steady_clock::now() >= waitEndTime;
        case CodeBlockType_E::MOVE_TO_POSITION:
        {
            std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
            if (now < nextMoveToPositionStatusCheck)
                return false;
            nextMoveToPositionStatusCheck = now + std::chrono::milliseconds(10);

            if (now - moveToPositionStartTime > std::chrono::seconds(10))
                return true;

            for (mab::MD* md : addedMdsInBlockScript)
            {
                md->readRegisters(md->m_mdRegisters.position, md->m_mdRegisters.velocity);
                float pos = float(md->m_mdRegisters.position.value);
                float vel = float(md->m_mdRegisters.velocity.value);

                if (std::abs(task.movePosition - pos) > task.setWindowPosition ||
                    std::abs(vel) > 0.1f)
                    return false;
            }

            for (mab::MD* md : addedMdsInBlockScript)
            {
                md->zero();
                md->setTargetPosition(0.0f);
            }
            return true;
        }
        default:
            return true;
    }
}

int HardwareThread::nextTask(int index)
{
    Task_S& task = localTasks[index];

    if (task.type == CodeBlockType_E::REPEAT_N_TIMES && task.loopsLeft <= 0)
        return task.jumpTo + 1;
    if (task.type == CodeBlockType_E::REPEAT_FOR_TIME && task.waitTime <= 0.0f)
        return task.jumpTo + 1;

    if (task.type == CodeBlockType_E::REPEAT_END)
    {
        Task_S& header = localTasks[task.jumpTo];

        if (header.type == CodeBlockType_E::REPEAT_N_TIMES)
        {
            header.loopsLeft--;
            if (header.loopsLeft > 0)
                return task.jumpTo + 1;
        }
        else if (header.type == CodeBlockType_E::REPEAT_FOR_TIME)
        {
            float elapsedTime = std::chrono::duration<float>(std::chrono::steady_clock::now() -
                                                             header.forNSecondsLoopStart)
                                    .count();
            if (elapsedTime < header.waitTime)
                return task.jumpTo + 1;
            else
            {
                for (mab::MD* md : addedMdsInBlockScript)
                    md->disable();
                waitForStop = true;
            }
        }
    }

    return index + 1;
}

void HardwareThread::startTask(Task_S& task)
{
    switch (task.type)
    {
        case CodeBlockType_E::REPEAT_N_TIMES:
            task.loopsLeft = task.repeatNumber;
            break;
        case CodeBlockType_E::REPEAT_FOR_TIME:
            task.forNSecondsLoopStart = std::chrono::steady_clock::now();
            break;
        case CodeBlockType_E::REPEAT_END:
            break;
        case CodeBlockType_E::MOVE_TO_POSITION:
            moveToPositionStartTime = std::chrono::steady_clock::now();
            for (mab::MD* md : addedMdsInBlockScript)
            {
                if (!task.oneUseParamSet)
                    md->setPositionWindow(task.setWindowPosition);
                md->setTargetPosition(task.movePosition);
            }
            task.oneUseParamSet = true;
            break;
        case CodeBlockType_E::MOVE_VELOCITY:
        {
            for (mab::MD* md : addedMdsInBlockScript)
            {
                if (!task.oneUseParamSet)
                    md->setVelocityWindow(task.setWindowVelocity);
                md->setTargetVelocity(task.moveVelocity);
            }
            task.oneUseParamSet = true;
            break;
        }
        case CodeBlockType_E::MOVE_TORQUE:
            for (mab::MD* md : addedMdsInBlockScript)
            {
                md->setTargetTorque(task.moveTorque);
            }
            break;
        case CodeBlockType_E::WAIT:
        {
            std::chrono::duration<float> waitTime(task.waitTime);
            waitEndTime = std::chrono::steady_clock::now() +
                          std::chrono::duration_cast<std::chrono::steady_clock::duration>(waitTime);
            break;
        }
        case CodeBlockType_E::ADD_MDS:
            addedMdsInBlockScript.clear();
            for (int i = 0; i < (int)task.mdIds.size(); i++)
            {
                mab::MD* md = findMD(task.mdIds[i]);

                if (md == nullptr)
                    continue;

                md->init();
                md->zero();

                addedMdsInBlockScript.push_back(md);
            }
            break;
        case CodeBlockType_E::SET_MODE:
            for (mab::MD* md : addedMdsInBlockScript)
            {
                addedMode = task.setMode;
                md->setMotionMode(task.setMode);
                md->enable();
            }
            break;
        case CodeBlockType_E::SET_GAINS:
            for (mab::MD* md : addedMdsInBlockScript)
            {
                switch (addedMode)
                {
                    case mab::MdMode_E::VELOCITY_PID:
                        md->setVelocityPIDparam(task.setKp, task.setKi, task.setKd, 1.0f);
                        break;
                    case mab::MdMode_E::POSITION_PID:
                    case mab::MdMode_E::POSITION_PID_DIRECT:
                        md->setPositionPIDparam(task.setKp, task.setKi, task.setKd, 1.0f);
                        break;
                    default:
                        break;
                }
            }
            break;
        default:
            printf("     type %d not supported yet, skipping\n", task.type);
            break;
    }
}

void HardwareThread::stopScript()
{
    scriptRunning   = false;
    taskStarted     = false;
    waitForStop     = true;
    tempTaskCounter = 0;

    if (!addedMdsInBlockScript.empty())
    {
        for (mab::MD* md : addedMdsInBlockScript)
        {
            md->disable();
        }
    }
}

void HardwareThread::updateScript()
{
    Task_S& task = localTasks[tempTaskCounter];

    if (waitForStop)
    {
        std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        if (now < nextStopCheck)
            return;
        nextStopCheck = now + std::chrono::milliseconds(10);

        for (mab::MD* md : addedMdsInBlockScript)
        {
            md->readRegisters(md->m_mdRegisters.velocity);
            if (std::abs(float(md->m_mdRegisters.velocity.value)) > 0.1f)
                return;
        }
        waitForStop = false;
    }

    if (!taskStarted)
    {
        startTask(task);
        taskStarted = true;
    }

    if (isTaskDone(task))
    {
        tempTaskCounter = nextTask(tempTaskCounter);
        taskStarted     = false;

        if (tempTaskCounter >= localTaskCounter)
        {
            scriptRunning = false;
        }
    }
}

/*

Helpers

*/

const char* HardwareThread::errorToString(mab::candleTypes::Error_t error)
{
    switch (error)
    {
        case mab::candleTypes::Error_t::OK:
            return "OK";
        case mab::candleTypes::Error_t::DEVICE_NOT_CONNECTED:
            return "DEVICE_NOT_CONNECTED";
        case mab::candleTypes::Error_t::INITIALIZATION_ERROR:
            return "INITIALIZATION_ERROR";
        case mab::candleTypes::Error_t::UNINITIALIZED:
            return "UNINITIALIZED";
        case mab::candleTypes::Error_t::DATA_TOO_LONG:
            return "DATA_TOO_LONG";
        case mab::candleTypes::Error_t::DATA_EMPTY:
            return "DATA_EMPTY";
        case mab::candleTypes::Error_t::RESPONSE_TIMEOUT:
            return "RESPONSE_TIMEOUT";
        case mab::candleTypes::Error_t::CAN_DEVICE_NOT_RESPONDING:
            return "CAN_DEVICE_NOT_RESPONDING";
        case mab::candleTypes::Error_t::TRANSMITTER_ERROR:
            return "TRANSMITTER_ERROR";
        case mab::candleTypes::Error_t::RECEIVER_ERROR:
            return "RECEIVER_ERROR";
        case mab::candleTypes::Error_t::INVALID_ID:
            return "INVALID_ID";
        case mab::candleTypes::Error_t::BAD_RESPONSE:
            return "BAD_RESPONSE";
        case mab::candleTypes::Error_t::NOT_SUPPORTED:
            return "NOT_SUPPORTED";
        case mab::candleTypes::Error_t::UNKNOWN_ERROR:
            return "UNKNOWN_ERROR";
        default:
            return "UNDEFINED";
    }
}

void HardwareThread::init()
{
    candle = nullptr;

    min = 0;

    timeoutCounter = 0;
    mds.clear();
}

void HardwareThread::candleLoop(std::atomic<bool>& isRunning)
{
    bool hardwareLastTestStarted = false;
    bool wasRecordingStarted     = false;

    std::chrono::time_point<std::chrono::steady_clock> nextExecTime =
        std::chrono::steady_clock::now();
    std::chrono::time_point<std::chrono::steady_clock> testStartTime =
        std::chrono::steady_clock::now();

    while (isRunning)
    {
        bool testStarted = m_data->testStarted.load();
        bool selectedMD  = m_data->selectedMD.load();

        if (!selectedMD)
            m_data->errorOccurred = false;
        bool updateParametersTest          = m_data->updateParametersTest.exchange(false);
        bool buttonDiscoverMdPressed       = m_data->buttonDiscoverMdPressed.exchange(false);
        bool buttonCancelDiscoverMDPressed = m_data->buttonCancelDiscoverMDPressed.exchange(false);
        bool buttonSelectMdPressed         = m_data->buttonSelectMdPressed.exchange(false);
        bool buttonSelectMDForDiagnosticsPressed =
            m_data->buttonSelectMDForDiagnosticsPressed.exchange(false);
        bool buttonClearErrorsPressed = m_data->buttonClearErrorsPressed.exchange(false);
        bool buttonClearErrorsDiagnosedPressed =
            m_data->buttonClearErrorsDiagnosedPressed.exchange(false);
        bool buttonSavePressed = m_data->buttonSavePressed.exchange(false);
        bool selectedCandle    = m_data->selectedCandle.exchange(false);

        bool estopPressed = m_global->estopButtonPressed;

        mab::MdMode_E currentMode;
        mab::canId_t  currentDiagnosedMD = m_data->selectedMDForDiagnosticsID;

        currentMode = m_data->currentMode;
        chosenID    = m_data->chosenID;

        {
            std::lock_guard<std::mutex> lock(m_data->mtx);

            if (m_data->instructionStarted)
            {
                localTaskCounter = m_data->scriptTaskCounter;
                for (int i = 0; i < localTaskCounter; i++)
                    localTasks[i] = m_data->scriptTasks[i];

                m_data->instructionStarted = false;

                tempTaskCounter = 0;
                taskStarted     = false;
                scriptRunning   = (localTaskCounter > 0);
            }
            m_data->instructionOngoing = scriptRunning;
            m_data->currentTask        = tempTaskCounter;

            if (m_data->instructionStopped)
            {
                stopScript();
                m_data->instructionStopped = false;
            }
        }

        std::chrono::steady_clock::time_point statusNow = std::chrono::steady_clock::now();
        bool refreshStatus = mdListChanged || (statusNow - lastStatusTime >= STATUS_PERIOD);

        bool slowTick = (statusNow - lastSlowTime >= SLOW_PERIOD);
        if (slowTick)
            lastSlowTime = statusNow;

        const bool startRecording = (testStarted && m_global->recordDuringTest.load()) ||
                                    (scriptRunning && m_global->recordDuringScriptTest.load());

        if (startRecording != wasRecordingStarted)
        {
            std::lock_guard<std::mutex> recLock(m_global->recMtx);
            m_global->autoRecordCount += startRecording ? 1 : -1;

            if (startRecording && !m_global->recording)
            {
                m_global->recordStartTime = std::chrono::steady_clock::now();
                m_global->startedByTest   = true;
                m_global->recording       = true;
            }
            if (m_global->autoRecordCount == 0 && m_global->startedByTest)
            {
                m_global->recording     = false;
                m_global->startedByTest = false;
            }
        }
        wasRecordingStarted    = startRecording;
        const bool isRecording = m_global->recording;

        if (selectedCandle)
        {
            if (candle != nullptr)
            {
                for (auto& md : mds)
                    md->disable();
                disconnectCandle();
            }

            {
                std::lock_guard<std::mutex> lock(m_data->mtx);
                m_data->errorMessage            = "CANdle Disconnected";
                m_data->errorConnectionOccurred = true;
            }

            std::unique_ptr<mab::I_CommunicationInterface> bus;

            commonMemory_S::busType_E busType = m_data->busType;

            if (busType == commonMemory_S::busType_E::USB)
            {
                bus = std::make_unique<mab::USB>(
                    mab::Candle::CANDLE_VID, mab::Candle::CANDLE_PID, m_data->chosenSerial);
            }
            if (busType == commonMemory_S::busType_E::SPI)
            {
                bus = std::make_unique<mab::SPI>();
            }

            if (bus)
            {
                bool interfaceConnected = false;

                for (int i = 0; i < MAX_CONNECT_RETRIES && isRunning; i++)
                {
                    {
                        std::lock_guard<std::mutex> usbLock(m_global->usbMtx);
                        if (bus->connect() == mab::I_CommunicationInterface::Error_t::OK)
                        {
                            interfaceConnected = true;
                            break;
                        }
                    }

                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                }

                if (interfaceConnected)
                {
                    mab::CANdleDatarate_E candleDatarate = mab::CANdleDatarate_E::CAN_DATARATE_1M;

                    {
                        std::lock_guard<std::mutex> usbLock(m_global->usbMtx);
                        candle = mab::attachCandle(candleDatarate, std::move(bus));
                    }

                    if (candle != nullptr)
                    {
                        m_data->candleAvailable = true;
                        m_data->updatedVersion  = true;

                        std::lock_guard<std::mutex> lock(m_data->mtx);
                        m_data->errorMessage            = "CANdle Connected";
                        m_data->errorConnectionOccurred = false;
                    }
                    m_data->candleDatarate = candleDatarate;
                }
            }
        }

        if (candle != nullptr && slowTick)
        {
            mab::candleTypes::Error_t errMsg = candle->legacyCheckConnection();

            if (errMsg == mab::candleTypes::Error_t::RESPONSE_TIMEOUT ||
                errMsg == mab::candleTypes::Error_t::RECEIVER_ERROR ||
                errMsg == mab::candleTypes::Error_t::TRANSMITTER_ERROR)
            {
                timeoutCounter += 1;
            }

            if (errMsg == mab::candleTypes::Error_t::OK)
                timeoutCounter = 0;

            if (errMsg == mab::candleTypes::Error_t::DEVICE_NOT_CONNECTED || timeoutCounter > 5)
            {
                disconnectCandle();
                buttonDiscoverMdPressed = false;
            }
            else if (errMsg == mab::candleTypes::Error_t::NOT_SUPPORTED)
            {
                disconnectCandle();
                buttonDiscoverMdPressed = false;
                m_data->updatedVersion  = false;
            }
        }

        if (estopPressed && !previousEstopPressed)
        {
            m_data->testStarted        = false;
            m_data->instructionStopped = true;

            for (auto& md : mds)
            {
                md->disable();
            }
        }
        previousEstopPressed = estopPressed;

        if (candle != nullptr && !estopPressed)
        {
            if (buttonDiscoverMdPressed)
            {
                m_data->discoverOngoing = true;
                min                     = 0;
                {
                    std::lock_guard<std::mutex> lock(m_data->mtx);
                    stopScript();
                    addedMdsInBlockScript.clear();
                    mds.clear();
                }
                mdListChanged = true;
            }

            if (buttonCancelDiscoverMDPressed)
                m_data->discoverOngoing = false;

            if (m_data->discoverOngoing)
            {
                for (mab::canId_t id = min; id < min + DISCOVER_STEP && id <= MAX_VALID_ID; id++)
                {
                    std::unique_ptr<mab::MD> md = std::make_unique<mab::MD>(id, candle);

                    md->setLogLevel(Logger::LogLevel_E::SILENT);

                    if (md->init() != mab::MD::Error_t::OK)
                        continue;

                    md->setLogLevel(Logger::LogLevel_E::ERROR_);

                    mds.push_back(std::move(md));
                    mdListChanged = true;
                }

                min += DISCOVER_STEP;

                if (min > MAX_VALID_ID)
                {
                    m_data->discoverOngoing = false;
                    min                     = 0;
                }
            }

            if (scriptRunning)
                updateScript();

            if (buttonSelectMDForDiagnosticsPressed)
            {
                getDiagnostics(currentDiagnosedMD);
                getErrorInfo(currentDiagnosedMD);
            }
            else if (buttonClearErrorsDiagnosedPressed && currentDiagnosedMD != 0)
            {
                if (mab::MD* md = findMD(currentDiagnosedMD))
                    md->clearErrors();
                getErrorInfo(currentDiagnosedMD);
            }
            else if (currentDiagnosedMD != 0 && slowTick && !testStarted && !scriptRunning)
            {
                getErrorInfo(currentDiagnosedMD);
            }

            if (refreshStatus)
                mdStatusLocal.clear();

            for (auto it = mds.begin(); it != mds.end();)
            {
                mab::MD& md = **it;

                if (!testStarted && slowTick)
                {
                    if (communicationCheck(md) == mab::MD::Error_t::TRANSFER_FAILED)
                    {
                        std::chrono::time_point<std::chrono::steady_clock> now =
                            std::chrono::steady_clock::now();

                        if (errorStartTimes.find(md.m_canId) == errorStartTimes.end())
                        {
                            errorStartTimes[md.m_canId] = now;
                        }
                        else
                        {
                            long elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                               now - errorStartTimes[md.m_canId])
                                               .count();

                            if (elapsed > MD_TIMEOUT)
                            {
                                mab::canId_t removeID = md.m_canId;
                                stopScript();
                                addedMdsInBlockScript.clear();
                                it = mds.erase(it);

                                m_data->selectedMD = false;

                                errorStartTimes.erase(removeID);

                                mdListChanged = true;

                                continue;
                            }
                        }
                    }
                    else
                    {
                        errorStartTimes.erase(md.m_canId);
                    }
                }

                if (refreshStatus)
                {
                    MDStatus_S status;
                    status.id     = md.m_canId;
                    bool testedMD = testStarted && md.m_canId == chosenID;
                    if (!testedMD)
                        readLiveValues(md, status);

                    mdStatusLocal.push_back(status);
                }

                if (md.m_canId == chosenID && selectedMD != false)
                {
                    checkConnectionStatus(md, chosenID);

                    if (buttonClearErrorsPressed)
                    {
                        md.clearErrors();
                        checkQuickStatus(md);
                    }

                    if (!testStarted && selectedMD && slowTick)
                    {
                        checkQuickStatus(md);
                    }

                    if (!testStarted && buttonSavePressed)
                    {
                        switch (currentMode)
                        {
                            case mab::MdMode_E::IDLE:
                                break;
                            case mab::MdMode_E::VELOCITY_PID:
                                updateVelParameters();
                                md.setVelocityPIDparam(m_data->Kp_vel,
                                                       m_data->Ki_vel,
                                                       m_data->Kd_vel,
                                                       m_data->integralMax_vel);
                                md.setVelocityWindow(m_data->velocityWindow);
                                md.save();
                                break;
                            case mab::MdMode_E::POSITION_PID:
                                updateVelParameters();
                                updatePosParameters();
                                md.setVelocityPIDparam(m_data->Kp_vel,
                                                       m_data->Ki_vel,
                                                       m_data->Kd_vel,
                                                       m_data->integralMax_vel);
                                md.setPositionPIDparam(m_data->Kp_pos,
                                                       m_data->Ki_pos,
                                                       m_data->Kd_pos,
                                                       m_data->integralMax_pos);
                                md.setPositionWindow(m_data->positionWindow);
                                md.save();
                                break;
                            case mab::MdMode_E::POSITION_PID_DIRECT:
                                updatePosParameters();
                                md.setPositionPIDparam(m_data->Kp_pos,
                                                       m_data->Ki_pos,
                                                       m_data->Kd_pos,
                                                       m_data->integralMax_pos);
                                md.setPositionWindow(m_data->positionWindow);
                                md.save();
                                break;
                            case mab::MdMode_E::IMPEDANCE:
                                updateImpParameters();
                                md.setImpedanceParams(m_data->Kp_imp, m_data->Kd_imp);
                                md.save();
                                break;
                            case mab::MdMode_E::RAW_TORQUE:  // case unused
                                break;
                            case mab::MdMode_E::VELOCITY_PROFILE:
                                updateVelParameters();
                                updatePosParameters();
                                md.setVelocityPIDparam(m_data->Kp_vel,
                                                       m_data->Ki_vel,
                                                       m_data->Kd_vel,
                                                       m_data->integralMax_vel);
                                md.setPositionPIDparam(m_data->Kp_pos,
                                                       m_data->Ki_pos,
                                                       m_data->Kd_pos,
                                                       m_data->integralMax_pos);
                                md.setVelocityWindow(m_data->velocityWindow);
                                md.setPositionWindow(m_data->positionWindow);
                                md.save();
                                break;
                            case mab::MdMode_E::POSITION_PROFILE:
                                updateVelParameters();
                                updatePosParameters();
                                md.setVelocityPIDparam(m_data->Kp_vel,
                                                       m_data->Ki_vel,
                                                       m_data->Kd_vel,
                                                       m_data->integralMax_vel);
                                md.setPositionPIDparam(m_data->Kp_pos,
                                                       m_data->Ki_pos,
                                                       m_data->Kd_pos,
                                                       m_data->integralMax_pos);
                                md.setVelocityWindow(m_data->velocityWindow);
                                md.setPositionWindow(m_data->positionWindow);
                                md.save();
                                break;
                            default:
                                break;
                        }
                    }

                    if (buttonSelectMdPressed)
                    {
                        md.init();
                        downloadParameters(md);
                    }

                    if (!testStarted && hardwareLastTestStarted)
                    {
                        {
                            std::lock_guard<std::mutex> lock(m_data->mtx);
                            m_data->testOngoing                = false;
                            m_data->buttonAutomaticTestPressed = false;
                        }
                        md.disable();
                    }

                    if (testStarted && !hardwareLastTestStarted)
                    {
                        updateParametersTest         = true;
                        m_data->updateParametersTest = true;
                    }
                    hardwareLastTestStarted = testStarted;

                    if (updateParametersTest)
                    {
                        m_data->reset();

                        md.zero();  // ZEROING FOR SAFETY TODO
                        if (md.setMotionMode(currentMode) != mab::MD::Error_t::OK)
                        {
                            std::cout << "MD mode setting failed \n";
                        }

                        switch (currentMode)
                        {
                            case mab::MdMode_E::IDLE:
                                break;
                            case mab::MdMode_E::VELOCITY_PID:
                                m_data->targetVelocity = m_data->targetVelocitySlider;
                                m_data->targetPosition = 0.0f;
                                updateVelParameters();
                                md.setVelocityPIDparam(m_data->Kp_vel,
                                                       m_data->Ki_vel,
                                                       m_data->Kd_vel,
                                                       m_data->integralMax_vel);
                                md.setVelocityWindow(m_data->velocityWindow);
                                break;
                            case mab::MdMode_E::POSITION_PID:
                                m_data->targetPosition = m_data->targetPositionSlider;
                                m_data->targetVelocity = 0.0f;
                                updateVelParameters();
                                updatePosParameters();
                                md.setVelocityPIDparam(m_data->Kp_vel,
                                                       m_data->Ki_vel,
                                                       m_data->Kd_vel,
                                                       m_data->integralMax_vel);
                                md.setPositionPIDparam(m_data->Kp_pos,
                                                       m_data->Ki_pos,
                                                       m_data->Kd_pos,
                                                       m_data->integralMax_pos);
                                md.setPositionWindow(m_data->positionWindow);
                                break;
                            case mab::MdMode_E::POSITION_PID_DIRECT:
                                m_data->targetPosition = m_data->targetPositionSlider;
                                m_data->targetVelocity = 0.0f;
                                updatePosParameters();
                                md.setPositionPIDparam(m_data->Kp_pos,
                                                       m_data->Ki_pos,
                                                       m_data->Kd_pos,
                                                       m_data->integralMax_pos);
                                md.setPositionWindow(m_data->positionWindow);
                                break;
                            case mab::MdMode_E::IMPEDANCE:
                                m_data->targetPosition = m_data->targetPositionSlider;
                                updateImpParameters();
                                md.setImpedanceParams(m_data->Kp_imp, m_data->Kd_imp);
                                break;
                            case mab::MdMode_E::RAW_TORQUE:  // case unused
                                break;
                            case mab::MdMode_E::VELOCITY_PROFILE:
                                m_data->targetPosition     = m_data->targetPositionSlider;
                                m_data->targetVelocity     = m_data->targetVelocitySlider;
                                m_data->targetAcceleration = m_data->targetAccelerationSlider;
                                m_data->targetDeceleration = m_data->targetDecelerationSlider;
                                updateVelParameters();
                                updatePosParameters();
                                md.setVelocityPIDparam(m_data->Kp_vel,
                                                       m_data->Ki_vel,
                                                       m_data->Kd_vel,
                                                       m_data->integralMax_vel);
                                md.setPositionPIDparam(m_data->Kp_pos,
                                                       m_data->Ki_pos,
                                                       m_data->Kd_pos,
                                                       m_data->integralMax_pos);
                                md.setVelocityWindow(m_data->velocityWindow);
                                md.setPositionWindow(m_data->positionWindow);
                                break;
                            case mab::MdMode_E::POSITION_PROFILE:
                                m_data->targetPosition     = m_data->targetPositionSlider;
                                m_data->targetVelocity     = m_data->targetVelocitySlider;
                                m_data->targetAcceleration = m_data->targetAccelerationSlider;
                                m_data->targetDeceleration = m_data->targetDecelerationSlider;
                                updateVelParameters();
                                updatePosParameters();
                                md.setVelocityPIDparam(m_data->Kp_vel,
                                                       m_data->Ki_vel,
                                                       m_data->Kd_vel,
                                                       m_data->integralMax_vel);
                                md.setPositionPIDparam(m_data->Kp_pos,
                                                       m_data->Ki_pos,
                                                       m_data->Kd_pos,
                                                       m_data->integralMax_pos);
                                md.setVelocityWindow(m_data->velocityWindow);
                                md.setPositionWindow(m_data->positionWindow);
                                break;
                            default:
                                break;
                        }

                        {
                            std::lock_guard<std::mutex> lock(m_data->mtx);
                            uint32_t                    writeData =
                                m_data->plotWriteData.load(std::memory_order_relaxed);

                            uint32_t indexBeforeStep = writeData % commonMemory_S::PLOT_BUFFER_SIZE;
                            m_data->plotTime[indexBeforeStep]           = 0.0f;
                            m_data->plotVelocity[indexBeforeStep]       = 0.0f;
                            m_data->plotPosition[indexBeforeStep]       = 0.0f;
                            m_data->plotTorque[indexBeforeStep]         = 0.0f;
                            m_data->plotTargetVelocity[indexBeforeStep] = 0.0f;
                            m_data->plotTargetPosition[indexBeforeStep] = 0.0f;
                            m_data->plotTargetTorque[indexBeforeStep]   = 0.0f;

                            uint32_t indexOnStep =
                                (writeData + 1) % commonMemory_S::PLOT_BUFFER_SIZE;
                            m_data->plotTime[indexOnStep]           = beginStepTime;
                            m_data->plotVelocity[indexOnStep]       = 0.0f;
                            m_data->plotPosition[indexOnStep]       = 0.0f;
                            m_data->plotTorque[indexOnStep]         = 0.0f;
                            m_data->plotTargetVelocity[indexOnStep] = m_data->targetVelocity;
                            m_data->plotTargetPosition[indexOnStep] = m_data->targetPosition;
                            m_data->plotTargetTorque[indexOnStep]   = m_data->targetTorque;

                            m_data->plotWriteData.store(writeData + 2, std::memory_order_release);
                        }

                        md.enable();
                        m_data->updateParametersTest = false;

                        std::chrono::microseconds delayStep(
                            static_cast<int>(beginStepTime * 1000000.0f));
                        testStartTime = std::chrono::steady_clock::now() - delayStep;
                    }

                    if ((testStarted && currentMode != mab::MdMode_E::IDLE))
                    {
                        {
                            std::lock_guard<std::mutex> lock(m_data->mtx);
                            m_data->testOngoing = true;
                        }

                        std::chrono::time_point<std::chrono::steady_clock> now =
                            std::chrono::steady_clock::now();
                        std::chrono::duration<float> elapsed         = now - testStartTime;
                        float                        realTimeSeconds = elapsed.count();

                        testMD(md);

                        md.readRegisters(md.m_mdRegisters.velocity,
                                         md.m_mdRegisters.position,
                                         md.m_mdRegisters.torque,
                                         md.m_mdRegisters.quickStatus,
                                         md.m_mdRegisters.motorTemperature,
                                         md.m_mdRegisters.mosfetTemperature);

                        float vel        = float(md.m_mdRegisters.velocity.value);
                        float pos        = float(md.m_mdRegisters.position.value);
                        float trq        = float(md.m_mdRegisters.torque.value);
                        float mosfetTemp = float(md.m_mdRegisters.mosfetTemperature.value);

                        if (refreshStatus && !mdStatusLocal.empty())
                            copyLiveValues(md, mdStatusLocal.back());

                        mab::MDStatus::decode(md.m_mdRegisters.quickStatus.value,
                                              statuses.quickStatus);

                        std::lock_guard<std::mutex> lock(m_data->mtx);

                        for (const auto& [bit, status] : statuses.quickStatus)
                        {
                            if (bit == mab::MDStatus::QuickStatusBits::TargetPositionReached)
                            {
                                continue;
                            }
                            if (!status.isSet())
                            {
                                continue;
                            }
                            m_data->testStarted                = false;
                            m_data->errorQuickStatusMessage    = status.name;
                            m_data->errorQuickStatusOccurred   = true;
                            m_data->currentMode                = mab::MdMode_E::IDLE;
                            m_data->buttonAutomaticTestPressed = false;
                            m_data->errorOccurred              = true;
                        }

                        uint32_t writeData = m_data->plotWriteData.load(std::memory_order_relaxed);
                        uint32_t idx       = writeData % commonMemory_S::PLOT_BUFFER_SIZE;

                        m_data->plotTime[idx]           = realTimeSeconds;
                        m_data->plotVelocity[idx]       = vel;
                        m_data->plotPosition[idx]       = pos;
                        m_data->plotTorque[idx]         = trq;
                        m_data->plotTargetVelocity[idx] = m_data->targetVelocity;
                        m_data->plotTargetPosition[idx] = m_data->targetPosition;
                        m_data->plotTargetTorque[idx]   = m_data->targetTorque;
                        m_data->plotWriteData.store(writeData + 1, std::memory_order_release);

                        if (isRecording)
                        {
                            std::lock_guard<std::mutex> recLock(m_global->recMtx);

                            RecordSample_S sample = {};
                            sample.time =
                                std::chrono::duration<double>(now - m_global->recordStartTime)
                                    .count();
                            sample.id          = md.m_canId;
                            sample.candleIndex = m_candleIndex;
                            sample.position    = pos;
                            sample.velocity    = vel;
                            sample.torque      = trq;
                            sample.mosfetTemp  = mosfetTemp;

                            m_global->recPending.push_back(sample);
                        }
                    }
                }
                ++it;
            }

            if (refreshStatus)
            {
                {
                    std::lock_guard<std::mutex> lock(m_data->mtx);

                    if (mdListChanged)
                    {
                        m_data->setupDevicePlots(mdStatusLocal);
                        monitorStartTime = statusNow;
                    }
                    const float monitorTime =
                        std::chrono::duration<float>(statusNow - monitorStartTime).count();
                    const int count =
                        std::min(m_data->devicePlotsCount.load(std::memory_order_relaxed),
                                 static_cast<int>(mdStatusLocal.size()));
                    for (int i = 0; i < count; ++i)
                    {
                        const MDStatus_S& status = mdStatusLocal[i];
                        if (!status.valid)
                            continue;
                        DevicePlot_S& plot      = m_data->devicePlots[i];
                        uint32_t      writeData = plot.writeData.load(std::memory_order_relaxed);
                        uint32_t      idx       = writeData % DevicePlot_S::SIZE;
                        plot.time[idx]          = monitorTime;
                        plot.velocity[idx]      = status.velocity;
                        plot.position[idx]      = status.position;
                        plot.torque[idx]        = status.torque;
                        plot.mosfetTemp[idx]    = status.driverTemp;
                        plot.writeData.store(writeData + 1, std::memory_order_release);
                    }

                    if (isRecording)
                    {
                        std::lock_guard<std::mutex> reclock(m_global->recMtx);

                        const double recordTime =
                            std::chrono::duration<double>(statusNow - m_global->recordStartTime)
                                .count();

                        for (size_t i = 0; i < mdStatusLocal.size(); ++i)
                        {
                            const MDStatus_S& status = mdStatusLocal[i];
                            if (!status.valid)
                                continue;
                            if (testStarted && currentMode != mab::MdMode_E::IDLE &&
                                status.id == chosenID)
                                continue;

                            RecordSample_S sample;
                            sample.time        = recordTime;
                            sample.id          = status.id;
                            sample.candleIndex = m_candleIndex;
                            sample.position    = status.position;
                            sample.velocity    = status.velocity;
                            sample.torque      = status.torque;
                            sample.mosfetTemp  = status.driverTemp;

                            m_global->recPending.push_back(sample);
                        }
                    }

                    m_data->mdStatus.swap(mdStatusLocal);
                }
                mdListChanged = false;

                lastStatusTime = statusNow;
            }
        }

        if (candle == nullptr)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            nextExecTime = std::chrono::steady_clock::now();
            continue;
        }

        nextExecTime += dt;

        std::chrono::time_point<std::chrono::steady_clock> now = std::chrono::steady_clock::now();

        if (now < nextExecTime)
        {
            std::chrono::duration<float> timeLeft       = nextExecTime - now;
            std::chrono::milliseconds    sleepThreshold = std::chrono::milliseconds(1);

            if (timeLeft > sleepThreshold)
            {
                std::this_thread::sleep_for(timeLeft - sleepThreshold);
            }
            while (std::chrono::steady_clock::now() < nextExecTime)
            {
                std::this_thread::yield();
            }
        }
        else
            nextExecTime = std::chrono::steady_clock::now();
    }

    if (candle != nullptr)
    {
        for (auto& md : mds)
            md->disable();
        disconnectCandle();
    }
}