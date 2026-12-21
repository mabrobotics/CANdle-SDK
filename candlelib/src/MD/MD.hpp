#pragma once

#include "mab_types.hpp"
#include "md_types.hpp"
#include "logger.hpp"
#include "manufacturer_data.hpp"
#include "candle_types.hpp"
#include "MDStatus.hpp"
#include "MD_strings.hpp"
#include "candle.hpp"

#include <cstring>

#include <utility>
#include <functional>
#include <tuple>
#include <unordered_map>
#include <string>
#include <vector>
#include <iomanip>
#include <future>

namespace mab
{
    struct MDStatus;
    /// @brief Software representation of MD device on the can network
    class MD
    {
        Logger m_log;

        manufacturerData_S m_mfData;

      public:
        /// @brief MD can node ID
        const canId_t m_canId;

        /// @brief Helper buffer for interacting with MD registers
        MDRegisters_S m_mdRegisters;

        /// @brief Helper buffer for storing MD status information
        MDStatus m_status;

        /// @brief The last quick (0x40) write response, see writeRegistersQuick
        MdQuickResponse_S m_quickResponse;

        std::optional<u32> m_timeout;

        /// @brief Possible errors present in this class
        enum class Error_t : u8
        {
            UNKNOWN_ERROR,
            OK,
            REQUEST_INVALID,
            TRANSFER_FAILED,
            NOT_CONNECTED,
            LEGACY_FW
        };

        /// @brief Create MD object instance
        /// @param canId can node id of MD
        /// @param transferCANFrame
        MD(canId_t canId, Candle* candle) : m_canId(canId), m_candle(candle)
        {
            m_log.m_layer = Logger::ProgramLayer_E::TOP;
            std::stringstream tag;
            tag << "MD" << std::setfill('0') << std::setw(4) << m_canId;
            m_log.m_tag = tag.str();
        }

        /// @brief Check communication with MD device
        /// @return Error if not connected
        Error_t init();

        /// @brief Blink the built-in LEDs
        Error_t blink();

        /// @brief Enable PWM output of the drive
        /// @return
        Error_t enable();

        /// @brief Disable PWM output of the drive
        /// @return
        Error_t disable();

        /// @brief Reset the driver
        /// @return
        Error_t reset();

        /// @brief Clear errors present in the driver
        /// @return
        Error_t clearErrors();

        /// @brief Save configuration data to the memory
        /// @return
        Error_t save();

        /// @brief Zero out the position of the encoder
        /// @return
        Error_t zero();

        /// @brief Set current limit associated with motor that is driven
        /// @param currentLimit Current limit in Amps
        /// @return
        Error_t setCurrentLimit(float currentLimit /*A*/);

        /// @brief Set update rate for the torque control loopmd.hpp
        /// @param torqueBandwidth Update rate in Hz
        /// @return
        Error_t setTorqueBandwidth(u16 torqueBandwidth /*Hz*/);

        /// @brief Set controller mode
        /// @param mode Mode selected
        /// @return
        Error_t setMotionMode(mab::MdMode_E mode);

        /// @brief Set position controller PID parameters
        /// @param kp
        /// @param ki
        /// @param kd
        /// @param integralMax
        /// @return
        Error_t setPositionPIDparam(float kp, float ki, float kd, float integralMax);

        /// @brief Set velocity controller PID parameters
        /// @param kp
        /// @param ki
        /// @param kd
        /// @param integralMax
        /// @return
        Error_t setVelocityPIDparam(float kp, float ki, float kd, float integralMax);

        /// @brief Set impedance controller parameters
        /// @param kp
        /// @param kd
        /// @return
        Error_t setImpedanceParams(float kp, float kd);

        /// @brief Set max torque to be output by the controller
        /// @param maxTorque max torque value in Nm
        /// @return
        Error_t setMaxTorque(float maxTorque /*Nm*/);

        /// @brief Set target velocity of the profile movement
        /// @param profileVelocity
        /// @return
        Error_t setProfileVelocity(float profileVelocity /*s^-1*/);

        /// @brief Set target profile acceleration when performing profile movement
        /// @param profileAcceleration
        /// @return
        Error_t setProfileAcceleration(float profileAcceleration /*s^-2*/);

        /// @brief Set target profile deceleration when performing profile movement
        /// @param profileDeceleration deceleration in s^-2
        /// @return
        Error_t setProfileDeceleration(float profileDeceleration /*s^-2*/);

        /// @brief  Set the symmetrical position window at which position reached flag is raised
        /// @param windowSize size of the window in radians. Spans symmetrically around target
        /// position.
        /// @return
        Error_t setPositionWindow(float windowSize /*rad*/);

        /// @brief Set target position
        /// @param position target position in radians
        /// @return
        Error_t setTargetPosition(float position /*rad*/);

        /// @brief Set target velocity
        /// @param velocity target velocity in radians per second
        /// @return
        Error_t setTargetVelocity(float velocity /*rad/s*/);

        /// @brief Set target torque
        /// @param torque target torque in Nm
        /// @return
        Error_t setTargetTorque(float torque /*Nm*/);

        /// @brief Request quick status update
        /// @return Quick Status map with bit positions as ids
        std::pair<const std::unordered_map<MDStatus::QuickStatusBits, MDStatus::StatusItem_S>,
                  Error_t>
        getQuickStatus();

        /// @brief Request main encoder status
        /// @return Main encoder status map with bit positions as ids
        std::pair<const std::unordered_map<MDStatus::EncoderStatusBits, MDStatus::StatusItem_S>,
                  Error_t>
        getMainEncoderStatus();

        /// @brief Request output encoder status
        /// @return Output encoder status map with bit positions as ids
        std::pair<const std::unordered_map<MDStatus::EncoderStatusBits, MDStatus::StatusItem_S>,
                  Error_t>
        getOutputEncoderStatus();

        /// @brief Request calibration status
        /// @return Calibration status map with bit positions as ids
        std::pair<const std::unordered_map<MDStatus::CalibrationStatusBits, MDStatus::StatusItem_S>,
                  Error_t>
        getCalibrationStatus();

        /// @brief Request bridge status
        /// @return Bridge status map with bit positions as ids
        std::pair<const std::unordered_map<MDStatus::BridgeStatusBits, MDStatus::StatusItem_S>,
                  Error_t>
        getBridgeStatus();

        /// @brief Request hardware status
        /// @return Hardware status map with bit positions as ids
        std::pair<const std::unordered_map<MDStatus::HardwareStatusBits, MDStatus::StatusItem_S>,
                  Error_t>
        getHardwareStatus();

        /// @brief Request communication status
        /// @return Communication status map with bit positions as ids
        std::pair<
            const std::unordered_map<MDStatus::CommunicationStatusBits, MDStatus::StatusItem_S>,
            Error_t>
        getCommunicationStatus();

        /// @brief Request motion status
        /// @return Motion status map with bit positions as ids
        std::pair<const std::unordered_map<MDStatus::MotionStatusBits, MDStatus::StatusItem_S>,
                  Error_t>
        getMotionStatus();

        /// @brief Request misc status
        /// @return Misc status map with bit positions as ids
        std::pair<const std::unordered_map<MDStatus::MiscStatusBits, MDStatus::StatusItem_S>,
                  Error_t>
        getMiscStatus();

        /// @brief Request config status
        /// @return Config status map with bit positions as ids
        std::pair<const std::unordered_map<MDStatus::ConfigStatusBits, MDStatus::StatusItem_S>,
                  Error_t>
        getConfigStatus();

        /// @brief Request position of the MD
        /// @return Position in radians
        std::pair<float, Error_t> getPosition();

        /// @brief Request current velocity of the MD
        /// @return Velocity in radians per second
        std::pair<float, Error_t> getVelocity();

        /// @brief Request current torque of the MD
        /// @return Torque in Nm
        std::pair<float, Error_t> getTorque();

        /// @brief Request output position if external encoder is configured
        /// @return Position in radians
        std::pair<float, Error_t> getOutputEncoderPosition();

        /// @brief Request output velocity if external encoder is configured
        /// @return Velocity in radians per second
        std::pair<float, Error_t> getOutputEncoderVelocity();

        /// @brief Request motor temperature
        /// @return Temperature in degrees celsius from 0 C to 125 C
        std::pair<u8, Error_t> getTemperature();

        /// @brief Set logging verbosity for this MD instance
        /// @param level log level, std::nullopt restores the default (global verbosity)
        void setLogLevel(std::optional<Logger::LogLevel_E> level);

        /// @brief Read register from the memory of the MD
        /// @tparam T Register entry underlying type (should be deducible)
        /// @param reg Register entry reference to be read from memory (reference is
        /// overwritten by received data)
        /// @return Error type on failure
        template <class T>
        inline Error_t readRegister(MDRegisterEntry_S<T>& reg)
        {
            auto result = readRegisterWithExtResponse(reg);
            return result.first;
        }

        /// @brief Read register from the memory of the MD
        /// @tparam T Register entry underlying type (should be deducible)
        /// @param reg Register entry reference to be read from memory (reference is
        /// overwritten by received data)
        /// @return Error type and MD Error Access Code on failure
        template <class T>
        inline std::pair<Error_t, MdRegisterAccessErrorCode> readRegisterWithExtResponse(
            MDRegisterEntry_S<T>& reg)
        {
            auto regTuple = std::make_tuple(std::reference_wrapper(reg));
            auto result   = readRegistersWithExtResponse(regTuple);
            reg           = std::get<0>(regTuple);
            return result;
        }

        /// @brief Read register by its address, for registers not listed in MDRegisters_S
        /// @param address Address of the register
        /// @param data Buffer the register value is read into
        /// @param size Size of the register value in bytes, has to match the register exactly
        /// @return Error type on failure
        Error_t readRegisterRaw(u16 address, u8* data, size_t size);

        /// @brief Write register to the memory of the MD
        /// @tparam T Register entry underlying type (should be deducible)
        /// @param reg Register entry reference to be written to memory
        /// @return Error on failure
        template <class T>
        inline Error_t writeRegister(MDRegisterEntry_S<T>& reg)
        {
            // Check if register has read-only access level
            if (reg.m_accessLevel == RegisterAccessLevel_E::RO)
            {
                std::string errMsg =
                    "Attempt to write to read-only register: " + std::string(reg.m_name);
                m_log.error(errMsg.c_str());
                return Error_t::REQUEST_INVALID;
            }

            auto regTuple = std::make_tuple(std::reference_wrapper(reg));
            return writeRegisters(regTuple);
        }

        /// @brief Read registers from the memory of the MD
        /// @tparam ...T Register underlying types
        /// @param ...regs References to the registers to be read from the MD memory (overwritten by
        /// read)
        /// @return Error type and MD Error Access Code on failure
        template <class... T>
        inline std::pair<Error_t, MdRegisterAccessErrorCode> readRegistersWithExtResponse(
            std::tuple<MDRegisterEntry_S<T>&...>& regs)
        {
            m_log.debug("Reading registers...");

            // Check if any registers have write-only access level
            bool        hasWriteOnlyRegister = false;
            std::string writeOnlyRegNames;
            std::apply(
                [&](auto&&... reg)
                {
                    ((hasWriteOnlyRegister |=
                      (reg.m_accessLevel == RegisterAccessLevel_E::WO)
                          ? (writeOnlyRegNames.append(writeOnlyRegNames.empty() ? "" : ", ")
                                 .append(std::string(reg.m_name)),
                             true)
                          : false),
                     ...);
                },
                regs);

            if (hasWriteOnlyRegister)
            {
                std::string errMsg = "Attempt to read write-only registers: " + writeOnlyRegNames;
                m_log.error(errMsg.c_str());
                return std::pair<Error_t, MdRegisterAccessErrorCode>(
                    Error_t::REQUEST_INVALID, MdRegisterAccessErrorCode::NONE);
            }

            // clear all the values for the incoming data from the MD
            std::apply([&](auto&&... reg) { ((reg.clear()), ...); }, regs);

            // Add protocol read header [0x41, 0x00]
            std::vector<u8> frame;
            frame.push_back((u8)MdFrameId_E::READ_REGISTER);
            frame.push_back((u8)0x0);
            // Add serialized register data to be read [LSB addr, MSB addr, payload-bytes...]
            std::vector<u8> payload = serializeMDRegisters(regs);
            frame.reserve(frame.size() + payload.size());
            for (auto byte : payload)
                frame.push_back(byte);
            auto readRegResult = transferCanFrame(frame, frame.size());
            // A drive that did not answer leaves no response, so it is checked before it is read
            if (readRegResult.second != candleTypes::Error_t::OK || readRegResult.first.empty())
            {
                m_log.error("Error while reading register!");
                return std::pair<Error_t, MdRegisterAccessErrorCode>(
                    Error_t::TRANSFER_FAILED, MdRegisterAccessErrorCode::NONE);
            }
            MdFrameId_E frameId = (MdFrameId_E)readRegResult.first.at(0);
            if (frameId == MdFrameId_E::RESPONSE_ERROR)
            {
                // the error frame is 4 bytes: id, code, then the register address
                if (readRegResult.first.size() < 4)
                {
                    m_log.error("Truncated register error response!");
                    return std::pair<Error_t, MdRegisterAccessErrorCode>(
                        Error_t::TRANSFER_FAILED, MdRegisterAccessErrorCode::NONE);
                }
                // communication ok, but there was problem with parsing/data format/handing
                mab::MdRegisterAccessErrorCode code =
                    (mab::MdRegisterAccessErrorCode)readRegResult.first.at(1);
                u16 registerAddress = *(u16*)&readRegResult.first.at(2);
                m_log.error("Error in register access %s, for register 0x%04X",
                            MDRegisterAccessError_S::toReadable(code).c_str(),
                            registerAddress);
                return std::pair<Error_t, MdRegisterAccessErrorCode>(Error_t::REQUEST_INVALID,
                                                                     code);
            }
            // delete response header
            readRegResult.first.erase(readRegResult.first.begin(), readRegResult.first.begin() + 2);
            bool deserializeFailed = deserializeMDRegisters(readRegResult.first, regs);
            if (deserializeFailed)
            {
                m_log.error("Error while parsing response!");
                return std::pair<Error_t, MdRegisterAccessErrorCode>(
                    Error_t::TRANSFER_FAILED, MdRegisterAccessErrorCode::NONE);
            }
            return std::pair<Error_t, MdRegisterAccessErrorCode>(Error_t::OK,
                                                                 MdRegisterAccessErrorCode::NONE);
        }
        /// @brief Read registers from the memory of the MD
        /// @tparam ...T Register underlying types
        /// @param ...regs References to the registers to be read from the MD memory (overwritten by
        /// read)
        /// @return Error type on failure
        template <class... T>
        inline Error_t readRegisters(MDRegisterEntry_S<T>&... regs)
        {
            auto regTuple   = std::tuple<MDRegisterEntry_S<T>&...>(regs...);
            auto resultPair = readRegisters(regTuple);
            return resultPair;
        }

        /// @brief Read registers from the memory of the MD
        /// @tparam ...T Register entry underlying type (should be deducible)
        /// @param regs Tuple with register references intended to be read (overwritten by read)
        /// @return Error type on failure
        template <class... T>
        inline Error_t readRegisters(std::tuple<MDRegisterEntry_S<T>&...>& regs)
        {
            return readRegistersWithExtResponse(regs).first;
        }

        /// @brief Request read of registers from the memory of the MD asynchronously (up to 64
        /// bytes per request)
        /// @tparam ...T Type of registers
        /// @param ...regs Register requests to be read (they will be overwritten by read)
        /// @return Future with error type on failure. Getting the future will ensure overwriting
        /// the read registers with requested data.
        template <class... T>
        inline std::future<Error_t> readRegistersAsync(MDRegisterEntry_S<T>&... regs)
        {
            auto regTuple =
                std::tuple<MDRegisterEntry_S<T>&...>(std::forward<MDRegisterEntry_S<T>&>(regs)...);
            auto resultPair = readRegistersAsync(std::move(regTuple));
            return resultPair;
        }

        /// @brief Request read of registers from the memory of the MD asynchronously (up to 64
        /// bytes per request)
        /// @tparam ...T Type of registers
        /// @param ...regs Register requests to be read (they will be overwritten by read)
        /// @return Future with error type on failure. Getting the future will ensure overwriting
        /// the read registers with requested data.
        template <class... T>
        inline std::future<Error_t> readRegistersAsync(std::tuple<MDRegisterEntry_S<T>&...> regs)
        {
            m_log.debug("Submitting register read frame...");

            // Add protocol read header [0x41, 0x00]
            std::vector<u8> frame;
            frame.push_back((u8)MdFrameId_E::READ_REGISTER);
            frame.push_back((u8)0x0);
            // Add serialized register data to be read [LSB addr, MSB addr, payload-bytes...]
            std::vector<u8> payload = serializeMDRegisters(regs);
            frame.reserve(frame.size() + payload.size());
            for (auto byte : payload)
                frame.push_back(byte);

            auto readRegResultFuture =
                m_candle->transferCANFrameAsync(m_canId, frame, frame.size());
            return std::async(
                std::launch::deferred,
                [](std::future<std::pair<std::vector<u8>, CANdleFrameAdapter::Error_t>>
                        readRegResultFuture,
                   auto regs) -> Error_t
                {
                    auto readRegResult = readRegResultFuture.get();
                    if (readRegResult.second != CANdleFrameAdapter::Error_t::OK ||
                        readRegResult.first.size() < 3)
                    {
                        return Error_t::TRANSFER_FAILED;
                    }
                    readRegResult.first.erase(readRegResult.first.begin(),
                                              readRegResult.first.begin() + 2);
                    bool deserializeFailed = deserializeMDRegisters(
                        readRegResult.first,
                        std::forward<std::tuple<MDRegisterEntry_S<T>&...>&>(regs));
                    if (deserializeFailed)
                    {
                        return Error_t::TRANSFER_FAILED;
                    }
                    return Error_t::OK;
                },
                std::move(readRegResultFuture),
                std::move(regs));
        }

        /// @brief Write registers to MD memory
        /// @tparam ...T Register entry underlying type (should be deducible)
        /// @param ...regs Registry references to be written to memory
        /// @return Error on failure
        template <class... T>
        inline Error_t writeRegisters(MDRegisterEntry_S<T>&... regs)
        {
            auto tuple = std::tuple<MDRegisterEntry_S<T>&...>(regs...);
            return writeRegisters(tuple);
        }

        /// @brief Write registers to MD memory
        /// @tparam ...T Register entry underlying type (should be deducible)
        /// @param regs Tuple of register reference to be written
        /// @return Error on failure
        template <class... T>
        inline Error_t writeRegisters(std::tuple<MDRegisterEntry_S<T>&...>& regs)
        {
            m_log.debug("Writing register...");
            // Print registers names
            std::apply([&](auto&&... reg)
                       { ((m_log.debug("Register %s", reg.m_name.data())), ...); },
                       regs);

            // Check has already been performed in the variadic template version if coming from
            // there Double-check here for direct tuple calls
            Error_t accessError = checkWriteAccess(regs);
            if (accessError != Error_t::OK)
                return accessError;

            std::vector<u8> frame;
            frame.push_back((u8)MdFrameId_E::WRITE_REGISTER);
            frame.push_back((u8)0x0);
            std::vector<u8> payload = serializeMDRegisters(regs);
            frame.reserve(frame.size() + payload.size());
            for (auto byte : payload)
                frame.push_back(byte);
            auto readRegResult = transferCanFrame(frame, frame.size());
            // A drive that did not answer leaves no response, so it is checked before it is read
            if (readRegResult.second != candleTypes::Error_t::OK || readRegResult.first.empty())
            {
                m_log.error("Error while writing register!");
                return Error_t::TRANSFER_FAILED;
            }

            MdFrameId_E frameId = (MdFrameId_E)readRegResult.first.at(0);

            if (frameId == MdFrameId_E::RESPONSE_LEGACY || frameId == MdFrameId_E::WRITE_REGISTER)
                return Error_t::OK;
            else if (frameId == MdFrameId_E::RESPONSE_ERROR)
            {
                // the error frame is 4 bytes: id, code, then the register address
                if (readRegResult.first.size() < 4)
                {
                    m_log.error("Truncated register error response!");
                    return Error_t::TRANSFER_FAILED;
                }
                // communication ok, but there was problem with parsing/data format/handing
                mab::MdRegisterAccessErrorCode code =
                    (mab::MdRegisterAccessErrorCode)readRegResult.first.at(1);
                u16 registerAddress = *(u16*)&readRegResult.first.at(2);
                m_log.error("Error in register access %s, for register 0x%04X",
                            MDRegisterAccessError_S::toReadable(code).c_str(),
                            registerAddress);
                return Error_t::REQUEST_INVALID;
            }
            else
            {
                m_log.error("Error in the register write response!");
                return Error_t::TRANSFER_FAILED;
            }
        }

        /// @brief Refuse a write that would touch a read-only register
        /// @param regs Tuple of register references about to be written
        /// @return REQUEST_INVALID when any of them is read-only
        template <class... T>
        inline Error_t checkWriteAccess(std::tuple<MDRegisterEntry_S<T>&...>& regs) const
        {
            std::string readOnlyRegNames;
            std::apply(
                [&](auto&&... reg)
                {
                    ((reg.m_accessLevel == RegisterAccessLevel_E::RO
                          ? (void)readOnlyRegNames.append(readOnlyRegNames.empty() ? "" : ", ")
                                .append(std::string(reg.m_name))
                          : (void)0),
                     ...);
                },
                regs);

            if (!readOnlyRegNames.empty())
            {
                m_log.error("Attempt to write to read-only registers: %s",
                            readOnlyRegNames.c_str());
                return Error_t::REQUEST_INVALID;
            }
            return Error_t::OK;
        }

        /// @brief Write register to MD memory using the quick write frame (0x40)
        /// @tparam T Register entry underlying type (should be deducible)
        /// @param reg Register entry reference to be written
        /// @return Default response of the MD and error on failure
        template <class T>
        inline std::pair<MdQuickResponse_S, Error_t> writeRegisterQuick(MDRegisterEntry_S<T>& reg)
        {
            auto regTuple = std::tuple<MDRegisterEntry_S<T>&>(reg);
            return writeRegistersQuick(regTuple);
        }

        /// @brief Write registers to MD memory using the quick write frame (0x40)
        /// @tparam ...T Register entry underlying type (should be deducible)
        /// @param ...regs Register references to be written
        /// @return Default response of the MD and error on failure
        template <class... T>
        inline std::pair<MdQuickResponse_S, Error_t> writeRegistersQuick(
            MDRegisterEntry_S<T>&... regs)
        {
            auto tuple = std::tuple<MDRegisterEntry_S<T>&...>(regs...);
            return writeRegistersQuick(tuple);
        }

        /// @brief Write registers to MD memory using the quick write frame (0x40)
        /// @details Unlike MdFrameId_E::WRITE_REGISTER (0x42), the MD answers 0x40 with its
        /// default response - a fixed frame carrying position, velocity, torque, quick status and
        /// motor temperature (see MdQuickResponse_S)
        /// @tparam ...T Register entry underlying type (should be deducible)
        /// @param regs Tuple of register references to be written
        /// @return Default response of the MD and error on failure
        template <class... T>
        inline std::pair<MdQuickResponse_S, Error_t> writeRegistersQuick(
            std::tuple<MDRegisterEntry_S<T>&...>& regs)
        {
            m_log.debug("Writing registers (quick frame)...");
            std::apply([&](auto&&... reg)
                       { ((m_log.debug("Register %s", reg.m_name.data())), ...); },
                       regs);

            MdQuickResponse_S response;

            Error_t accessError = checkWriteAccess(regs);
            if (accessError != Error_t::OK)
                return {response, accessError};

            std::vector<u8> frame;
            frame.push_back((u8)MdFrameId_E::WRITE_REGISTER_LEGACY);
            frame.push_back((u8)0x0);
            std::vector<u8> payload = serializeMDRegisters(regs);
            frame.reserve(frame.size() + payload.size());
            for (auto byte : payload)
                frame.push_back(byte);

            auto writeRegResult = transferCanFrame(frame, MD_QUICK_RESPONSE_SIZE);
            // the MD stays silent when the write did not succeed
            if (writeRegResult.second != candleTypes::Error_t::OK || writeRegResult.first.empty())
            {
                m_log.error("Error while writing registers!");
                return {response, Error_t::TRANSFER_FAILED};
            }

            MdFrameId_E frameId = (MdFrameId_E)writeRegResult.first.at(0);
            if (frameId != MdFrameId_E::RESPONSE_LEGACY)
            {
                m_log.error("Unexpected response frame id 0x%02X for quick register write!",
                            (u8)frameId);
                return {response, Error_t::TRANSFER_FAILED};
            }

            if (!deserializeMdQuickResponse(writeRegResult.first, response))
            {
                m_log.error("Quick register write response too short!");
                return {response, Error_t::TRANSFER_FAILED};
            }

            // mirror the response into the register buffer, so it holds the freshest state of the
            // drive without a separate read (aliased register names are kept in sync)
            m_quickResponse                         = response;
            m_mdRegisters.quickStatus.value         = response.quickStatus;
            m_mdRegisters.motorTemperature.value    = (f32)response.motorTemperature;
            m_mdRegisters.position.value            = response.mainEncoderPosition;
            m_mdRegisters.mainEncoderPosition.value = response.mainEncoderPosition;
            m_mdRegisters.velocity.value            = response.mainEncoderVelocity;
            m_mdRegisters.mainEncoderVelocity.value = response.mainEncoderVelocity;
            m_mdRegisters.torque.value              = response.motorTorque;
            m_mdRegisters.motorTorque.value         = response.motorTorque;
            if (response.hasOutputEncoderData)
            {
                m_mdRegisters.auxEncoderPosition.value = response.outputEncoderPosition;
                m_mdRegisters.auxEncoderVelocity.value = response.outputEncoderVelocity;
            }

            return {response, Error_t::OK};
        }

        /// @brief Write registers to MD memory asynchronously (up to 64 bytes per request)
        /// @tparam ...T Register entry underlying type (should be deducible)
        /// @param ...regs Registry references to be overwritten by data in the MD.
        /// @return Future with error on failure. Getting the future will ensure data has been
        /// written. It is required to check the return value of the future to ensure proper
        /// CANdle-SDK operation.
        template <class... T>
        inline std::future<Error_t> writeRegistersAsync(MDRegisterEntry_S<T>&... regs)
        {
            auto tuple = std::tuple<MDRegisterEntry_S<T>&...>(regs...);
            return writeRegistersAsync(tuple);
        }

        template <class... T>
        inline std::future<Error_t> writeRegistersAsync(std::tuple<MDRegisterEntry_S<T>&...>& regs)
        {
            m_log.debug("Submitting frame transfer request...");

            std::vector<u8> frame;
            frame.push_back((u8)MdFrameId_E::WRITE_REGISTER_LEGACY);
            frame.push_back((u8)0x0);
            std::vector<u8> payload = serializeMDRegisters(regs);
            frame.reserve(frame.size() + payload.size());
            for (auto byte : payload)
                frame.push_back(byte);
            auto writeRegResultFuture =
                m_candle->transferCANFrameAsync(m_canId, frame, frame.size());
            return std::async(
                std::launch::deferred,
                [](std::future<std::pair<std::vector<u8>, CANdleFrameAdapter::Error_t>>
                       writeRegResultFuture) -> Error_t
                {
                    auto result = writeRegResultFuture.get();
                    if (result.second == CANdleFrameAdapter::Error_t::OK)
                        return Error_t::OK;
                    else
                        return Error_t::TRANSFER_FAILED;
                },
                std::move(writeRegResultFuture));
        }

        /// @brief Helper method to handle md errors
        /// @return true on failure, false on normal operation
        inline bool isMDError(Error_t err)
        {
            switch (err)
            {
                case Error_t::OK:
                    return false;
                case Error_t::NOT_CONNECTED:
                    m_log.error("MD not connected!");
                    return true;
                case Error_t::REQUEST_INVALID:
                    m_log.error("Request is not valid!");
                    return true;
                case Error_t::TRANSFER_FAILED:
                    m_log.error("Transfer of CAN frame failed!");
                    return true;
                case Error_t::LEGACY_FW:
                    m_log.error("Legacy Firmware!");
                    return true;
                case Error_t::UNKNOWN_ERROR:
                    m_log.error("Unknown error!");
                    return true;
            }
            m_log.error("Unknown error!");
            return true;
        }

        static std::vector<canId_t> discoverMDs(Candle* candle);
        /// @brief Discover MDs with ids in range [minValueRange, maxValueRange] (inclusive)
        /// @param expected stop scanning once this many drives are found (0 = scan whole range)
        static std::vector<canId_t> discoverMDs(Candle* candle,
                                                canId_t minValueRange,
                                                canId_t maxValueRange,
                                                u32     expected = 0);

      private:
        Candle* const m_candle;

        inline const Candle* getCandle() const
        {
            if (m_candle != nullptr)
            {
                return m_candle;
            }
            m_log.error("Candle device empty!");
            return nullptr;
        }

        template <class... T>
        static inline std::vector<u8> serializeMDRegisters(
            std::tuple<MDRegisterEntry_S<T>&...>& regs)
        {
            std::vector<u8> serialized;
            std::apply(
                [&](auto&&... reg)
                {
                    ((serialized.insert(serialized.end(),
                                        reg.getSerializedRegister()->begin(),
                                        reg.getSerializedRegister()->end())),
                     ...);
                },
                regs);
            return serialized;
        }

        template <class... T>
        static inline bool deserializeMDRegisters(std::vector<u8>&                      output,
                                                  std::tuple<MDRegisterEntry_S<T>&...>& regs)
        {
            bool failure            = false;
            auto performForEachElem = [&](auto& reg)  // Capture by reference to modify 'failure'
            { failure |= !(reg.setSerializedRegister(output)); };

            std::apply([&](auto&... reg) { (performForEachElem(reg), ...); }, regs);

            return failure;
        }

        inline std::pair<std::vector<u8>, mab::candleTypes::Error_t> transferCanFrame(
            std::vector<u8> frameToSend, size_t responseSize) const
        {
            if (m_candle == nullptr)
            {
                m_log.error("Candle empty!");
                return {{}, candleTypes::Error_t::DEVICE_NOT_CONNECTED};
            }
            auto result = getCandle()->transferCANFrame(
                m_canId, frameToSend, responseSize, m_timeout.value_or(10 /*1 ms - one transfer*/));

            if (result.second != candleTypes::Error_t::OK)
            {
                m_log.error("Error while transfering CAN frame!");
            }
            return result;
        }
    };

}  // namespace mab
