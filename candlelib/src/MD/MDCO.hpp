#pragma once

#include <unistd.h>
#include "edsEntry.hpp"
#include "mab_types.hpp"
#include "logger.hpp"
#include "manufacturer_data.hpp"
#include "candle_types.hpp"
#include "candle.hpp"
#include "MDStatus.hpp"

#include <cstring>

#include <memory>
#include <utility>
#include <string>
#include <vector>
#include <iomanip>

namespace mab
{

    /// @brief Software representation of MD device on the can network
    class MDCO
    {
        static constexpr u16 SDO_REQUEST_BASE              = 0x600;
        static constexpr u8  INITIATE_SDO_UPLOAD_REQUEST   = 0x40;
        static constexpr u8  INITIATE_SDO_DOWNLOAD_REQUEST = 0x22;

        Logger m_log;

        manufacturerData_S m_mfData;

      public:
        /// @brief MD can node ID
        const canId_t m_canId;

        std::optional<u32> m_timeout;

        /// @brief Possible errors present in this class
        enum class Error_t
        {
            UNKNOWN_ERROR,
            OK,
            REQUEST_INVALID,
            TRANSFER_FAILED,
            NOT_CONNECTED,
            UNKNOWN_OBJECT
        };

        /// @brief Create MD object instance
        /// @param canId can node id of MD
        /// @param candle pointer to candle instance used for communication
        MDCO(canId_t canId, Candle* candle, std::shared_ptr<EDSObjectDictionary> od)
            : m_canId(canId), m_candle(candle), m_od(od)
        {
            m_log.m_layer = Logger::ProgramLayer_E::TOP;
            std::stringstream tag;
            tag << "MDCO" << std::setfill('0') << std::setw(3) << m_canId;
            m_log.m_tag = tag.str();
        }

        Error_t init();

        Error_t enable();

        Error_t disable();

        Error_t blink();

        Error_t save();

        Error_t zero();

        Error_t reset();

        Error_t clearErrors();

        Error_t setCurrentLimit(float currentLimit /*A*/);

        Error_t setTorqueBandwidth(u16 torqueBandwidth /*Hz*/);

        Error_t setOperationMode(mab::ModesOfOperation mode);

        /// @brief Read the firmware version of the drive
        /// @return version of the firmware and the result of the transfer
        std::pair<version_ut, Error_t> getFirmwareVersion();

        Error_t setPositionPIDparam(float kp, float ki, float kd, float integralMax);

        Error_t setVelocityPIDparam(float kp, float ki, float kd, float integralMax);

        Error_t setImpedanceParams(float kp, float kd);

        Error_t setMaxTorque(float maxTorque /*Nm*/);

        // Position, velocity and acceleration are in rad, rad/s and rad/s^2, converted to the
        // drive units declared by the SI unit objects (0x60A8..0x60AA) of the .eds. The CO
        // variants take and return the raw CANopen values of the objects instead

        Error_t setProfileVelocity(float profileVelocity /*rad/s*/);
        Error_t setProfileVelocityCO(u32 profileVelocity /*0x60A9 units*/);

        Error_t setProfileAcceleration(float profileAcceleration /*rad/s^2*/);
        Error_t setProfileAccelerationCO(u32 profileAcceleration /*0x60AA units*/);

        Error_t setProfileDeceleration(float profileDeceleration /*rad/s^2*/);
        Error_t setProfileDecelerationCO(u32 profileDeceleration /*0x60AA units*/);

        Error_t setPositionWindow(float windowSize /*rad*/);
        Error_t setPositionWindowCO(u32 windowSize /*0x60A8 units*/);

        Error_t setTargetPosition(float position /*rad*/);
        Error_t setTargetPositionCO(i32 position /*0x60A8 units*/);

        Error_t setTargetVelocity(float velocity /*rad/s*/);
        Error_t setTargetVelocityCO(i32 velocity /*0x60A9 units*/);

        Error_t setTargetTorque(float torque /*Nm*/);

        /// @brief Homing methods of 0x6098 (homing method), all manufacturer specific: the drive
        /// drives into a hard stop, the sign of the pair selects the search direction
        enum class HomingMethod : i8
        {
            HardStopCW    = -1,
            HardStopCCW   = -2,
            TorquePushCW  = -3,
            TorquePushCCW = -4,
        };

        /// @brief Homing progress as reported by 0x6041 (statusword) bits 12 and 13
        enum class HomingState
        {
            InProgress,
            Attained,
            Error,
        };

        Error_t setHomingMethod(HomingMethod method);

        Error_t setHomingVelocity(float velocity /*rad/s*/);
        Error_t setHomingVelocityCO(u32 velocity /*0x60A9 units*/);

        Error_t setHomingAcceleration(float acceleration /*rad/s^2*/);
        Error_t setHomingAccelerationCO(u32 acceleration /*0x60AA units*/);

        /// @brief Torque the drive takes as the hard stop, normalized: 1.0 is the rated torque
        Error_t setHomingTorque(float torque);

        Error_t setHomingMaxTravel(float maxTravel /*rad*/);
        Error_t setHomingMaxTravelCO(u32 maxTravel /*0x60A8 units*/);

        /// @brief Start the search, the drive must be in homing mode and operation enabled
        Error_t startHoming();

        /// @brief Abort a search in progress (0x6040 halt bit)
        Error_t abortHoming();

        std::pair<HomingState, Error_t> getHomingState();

        std::pair<const std::unordered_map<MDStatus::EncoderStatusBits, MDStatus::StatusItem_S>,
                  Error_t>
        getMainEncoderStatus();

        std::pair<const std::unordered_map<MDStatus::EncoderStatusBits, MDStatus::StatusItem_S>,
                  Error_t>
        getOutputEncoderStatus();

        std::pair<const std::unordered_map<MDStatus::CalibrationStatusBits, MDStatus::StatusItem_S>,
                  Error_t>
        getCalibrationStatus();

        std::pair<const std::unordered_map<MDStatus::BridgeStatusBits, MDStatus::StatusItem_S>,
                  Error_t>
        getBridgeStatus();

        std::pair<const std::unordered_map<MDStatus::HardwareStatusBits, MDStatus::StatusItem_S>,
                  Error_t>
        getHardwareStatus();

        std::pair<
            const std::unordered_map<MDStatus::CommunicationStatusBits, MDStatus::StatusItem_S>,
            Error_t>
        getCommunicationStatus();

        std::pair<const std::unordered_map<MDStatus::MotionStatusBits, MDStatus::StatusItem_S>,
                  Error_t>
        getMotionStatus();

        std::pair<float, Error_t> getPosition(/*rad*/);
        std::pair<i32, Error_t>   getPositionCO(/*0x60A8 units*/);

        std::pair<float, Error_t> getVelocity(/*rad/s*/);
        std::pair<i32, Error_t>   getVelocityCO(/*0x60A9 units*/);

        std::pair<float, Error_t> getTorque();

        std::pair<float, Error_t> getOutputEncoderPosition(/*rad*/);
        std::pair<i32, Error_t>   getOutputEncoderPositionCO(/*0x60A8 units*/);

        std::pair<float, Error_t> getOutputEncoderVelocity(/*rad/s*/);
        std::pair<i32, Error_t>   getOutputEncoderVelocityCO(/*0x60A9 units*/);

        std::pair<u8, Error_t> getTemperature(/*motor, C*/);

        std::pair<bool, Error_t> targetReached();

        /// @brief Set logging verbosity for this MDCO instance
        /// @param level log level, std::nullopt restores the default (global verbosity)
        void setLogLevel(std::optional<Logger::LogLevel_E> level)
        {
            m_log.m_optionalLevel = level;
        }

        Error_t readSDO(EDSEntry& edsEntry) const;

        Error_t writeSDO(EDSEntry& edsEntry) const;

        Error_t resetNMT() const;

        /// @brief NMT Reset communication, activates a newly written node-ID (0x2000:01)
        Error_t resetCommunicationNMT() const;

        /// @brief NMT Start remote node: pre-operational -> operational (PDOs enabled)
        Error_t startNMT() const;

        static std::vector<canId_t> discoverOpenMDs(Candle*                              candle,
                                                    std::shared_ptr<EDSObjectDictionary> od);

        Error_t enterConfigMode() const;

      private:
        Candle* m_candle;

        /// @brief Generate the Object Dictionary from the EDS file
        /// @return A vector of edsObject representing the Object Dictionary
        std::shared_ptr<EDSObjectDictionary> m_od;

        /// @brief Send an NMT command (CiA301: COB-ID 0x000, DLC 2) to this node
        Error_t sendNMT(u8 command) const;

        /// @brief Entry of a homing object, nullptr when the .eds predates md_1.5
        EDSEntry* homingEntry(u16 index, u8 subIndex);

        inline std::pair<std::vector<u8>, mab::candleTypes::Error_t> transferCanOpenFrame(
            i16 Id, std::vector<u8> frameToSend, size_t responseSize) const
        {
            if (m_candle == nullptr)
            {
                m_log.error("Candle empty!");
                return {{}, candleTypes::Error_t::DEVICE_NOT_CONNECTED};
            }
            auto result = m_candle->transferCANFrame(
                Id, frameToSend, responseSize, m_timeout.value_or(DEFAULT_CAN_TIMEOUT + 1));

            if (result.second != candleTypes::Error_t::OK)
            {
                m_log.error("Error while transfering CAN frame!");
            }
            return result;
        }
    };

}  // namespace mab
