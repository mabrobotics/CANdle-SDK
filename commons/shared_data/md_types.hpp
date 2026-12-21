#pragma once

#include <array>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <type_traits>
#include <tuple>
#include <vector>

#include "mab_types.hpp"

// DEFINE ALL OF THE MD REGISTERS HERE
#define REGISTER_LIST                                   \
    MD_REG(nullreg, u8, 0x000, RO)                      \
    MD_REG(canID, u32, 0x001, RW)                       \
    MD_REG(canBaudrate, u32, 0x002, RW)                 \
    MD_REG(canWatchdog, u16, 0x003, RW)                 \
                                                        \
    MD_REG(motorName, char[24], 0x010, RW)              \
    MD_REG(motorPolePairs, u32, 0x011, RW)              \
    MD_REG(motorKt, float, 0x012, RW)                   \
    MD_REG(motorIMax, float, 0x016, RW)                 \
    MD_REG(motorGearRatio, float, 0x017, RW)            \
    MD_REG(motorTorqueBandwidth, u16, 0x018, RW)        \
    MD_REG(motorResistance, float, 0x01B, RW)           \
    MD_REG(motorInductance, float, 0x01C, RW)           \
    MD_REG(motorKV, u16, 0x01D, RW)                     \
    MD_REG(motorCalibrationMode, u8, 0x01E, RW)         \
    MD_REG(motorThermistorType, u8, 0x01F, RW)          \
                                                        \
    MD_REG(auxEncoder, u8, 0x020, RW)                   \
    MD_REG(auxEncoderDir, float, 0x021, RW)             \
    MD_REG(auxEncoderVelocity, float, 0x023, RO)        \
    MD_REG(auxEncoderPosition, float, 0x024, RO)        \
    MD_REG(auxEncoderMode, u8, 0x025, RW)               \
    MD_REG(auxEncoderCalibrationMode, u8, 0x026, RW)    \
    MD_REG(dualEncoderAbsPosition, f32, 0x0027, RO)     \
    MD_REG(dualEncoderTeethMain, u16, 0x0028, RW)       \
    MD_REG(dualEncoderTeethAux, u16, 0x0029, RW)        \
                                                        \
    MD_REG(mainEncoder, u8, 0x002A, RW)                 \
    MD_REG(mainEncoderDir, float, 0x002B, RW)           \
                                                        \
    MD_REG(motorPosPidKp, float, 0x030, RW)             \
    MD_REG(motorPosPidKi, float, 0x031, RW)             \
    MD_REG(motorPosPidKd, float, 0x032, RW)             \
    MD_REG(motorPosPidOutput, float, 0x033, RO)         \
    MD_REG(motorPosPidWindup, float, 0x034, RW)         \
    MD_REG(motorPosPidIntegral, float, 0x035, RO)       \
                                                        \
    MD_REG(motorVelPidKp, float, 0x040, RW)             \
    MD_REG(motorVelPidKi, float, 0x041, RW)             \
    MD_REG(motorVelPidKd, float, 0x042, RW)             \
    MD_REG(motorVelPidOutput, float, 0x043, RO)         \
    MD_REG(motorVelPidWindup, float, 0x044, RW)         \
    MD_REG(motorVelPidIntegral, float, 0x045, RO)       \
                                                        \
    MD_REG(motorImpPidKp, float, 0x050, RW)             \
    MD_REG(motorImpPidKd, float, 0x051, RW)             \
                                                        \
    MD_REG(velocity, float, 0x062, RO)                  \
    MD_REG(position, float, 0x063, RO)                  \
    MD_REG(torque, float, 0x064, RO)                    \
    MD_REG(mainEncoderVelocity, float, 0x062, RO)       \
    MD_REG(mainEncoderPosition, float, 0x063, RO)       \
    MD_REG(motorTorque, float, 0x064, RO)               \
                                                        \
    MD_REG(homingMode, u8, 0x070, RW)                   \
    MD_REG(homingMaxTravel, float, 0x071, RW)           \
    MD_REG(homingVelocity, float, 0x072, RW)            \
    MD_REG(homingTorque, float, 0x073, RW)              \
    MD_REG(homingDir, u8, 0x074, RW)                    \
                                                        \
    MD_REG(runSaveCmd, u8, 0x080, WO)                   \
    MD_REG(runTestMainEncoderCmd, u8, 0x081, WO)        \
    MD_REG(runTestAuxEncoderCmd, u8, 0x082, WO)         \
    MD_REG(runCalibrateCmd, u8, 0x083, WO)              \
    MD_REG(runCalibrateAuxEncoderCmd, u8, 0x084, WO)    \
    MD_REG(runCalibratePiGains, u8, 0x085, WO)          \
    MD_REG(runHoming, u8, 0x086, WO)                    \
    MD_REG(runRestoreFactoryConfig, u8, 0x087, WO)      \
    MD_REG(runReset, u8, 0x088, WO)                     \
    MD_REG(runClearWarnings, u8, 0x089, WO)             \
    MD_REG(runClearErrors, u8, 0x08A, WO)               \
    MD_REG(runBlink, u8, 0x08B, WO)                     \
    MD_REG(runZero, u8, 0x08C, WO)                      \
    MD_REG(runCanReinit, u8, 0x08D, WO)                 \
    MD_REG(runTorqueSensorZero, u8, 0x008E, WO)         \
    MD_REG(runCustomTest, u8, 0x008F, WO)               \
                                                        \
    MD_REG(calAuxEncoderStdDev, float, 0x100, RO)       \
    MD_REG(calAuxEncoderMinE, float, 0x101, RO)         \
    MD_REG(calAuxEncoderMaxE, float, 0x102, RO)         \
    MD_REG(calMainEncoderStdDev, float, 0x103, RO)      \
    MD_REG(calMainEncoderMinE, float, 0x104, RO)        \
    MD_REG(calMainEncoderMaxE, float, 0x105, RO)        \
                                                        \
    MD_REG(maxPosition, float, 0x110, RW)               \
    MD_REG(minPosition, float, 0x111, RW)               \
    MD_REG(positionLimitMax, float, 0x110, RW)          \
    MD_REG(positionLimitMin, float, 0x111, RW)          \
    MD_REG(maxTorque, float, 0x112, RW)                 \
    MD_REG(maxVelocity, float, 0x113, RW)               \
    MD_REG(maxAcceleration, float, 0x114, RW)           \
    MD_REG(maxDeceleration, float, 0x115, RW)           \
                                                        \
    MD_REG(profileVelocity, f32, 0x120, RW)             \
    MD_REG(profileAcceleration, f32, 0x121, RW)         \
    MD_REG(profileDeceleration, f32, 0x122, RW)         \
    MD_REG(quickStopDeceleration, f32, 0x123, RW)       \
    MD_REG(positionWindow, f32, 0x124, RW)              \
    MD_REG(velocityWindow, f32, 0x125, RW)              \
    MD_REG(profileInterpolatedVelocity, f32, 0x126, RO) \
                                                        \
    MD_REG(motionModeCommand, u8, 0x140, WO)            \
    MD_REG(motionModeStatus, u8, 0x141, RO)             \
    MD_REG(state, u16, 0x142, RW)                       \
                                                        \
    MD_REG(targetPosition, float, 0x150, RW)            \
    MD_REG(targetVelocity, float, 0x151, RW)            \
    MD_REG(targetTorque, float, 0x152, RW)              \
                                                        \
    MD_REG(userGpioConfiguration, u8, 0x160, RW)        \
    MD_REG(userGpioState, u16, 0x161, RO)               \
                                                        \
    MD_REG(motorRatedCurrent, float, 0x180, RW)         \
    MD_REG(motorRatedTorque, float, 0x181, RW)          \
                                                        \
    MD_REG(torqueSensor, u8, 0x0200, RW)                \
    MD_REG(torqueSensorData, f32, 0x0201, RO)           \
    MD_REG(torqueSensorDir, f32, 0x0202, RW)            \
                                                        \
    MD_REG(shuntResistance, float, 0x700, RW)           \
    MD_REG(maxDriverCurrent, float, 0x701, RO)          \
                                                        \
    MD_REG(bootloaderBuildDate, u32, 0x7f8, RO)         \
    MD_REG(bootloaderHash, char[8], 0x7F9, RO)          \
    MD_REG(bootloaderVersion, u32, 0x7FA, RO)           \
    MD_REG(productionDate, char[6], 0x7FB, RO)          \
    MD_REG(productionBatch, char[24], 0x7FC, RO)        \
    MD_REG(uniqueID, char[12], 0x7FD, RO)               \
    MD_REG(hardwareRev, u8, 0x7FE, RO)                  \
    MD_REG(hardwareType, u8, 0x7FF, RO)                 \
    MD_REG(firmwareBuildDate, u32, 0x800, RO)           \
    MD_REG(firmwareHash, char[8], 0x801, RO)            \
    MD_REG(buildDate, u32, 0x800, RO)                   \
    MD_REG(commitHash, char[8], 0x801, RO)              \
    MD_REG(firmwareVersion, u32, 0x802, RO)             \
    MD_REG(legacyHardwareVersion, u8, 0x803, RO)        \
    MD_REG(quickStatus, u16, 0x805, RO)                 \
    MD_REG(mosfetTemperature, f32, 0x806, RO)           \
    MD_REG(motorTemperature, f32, 0x807, RO)            \
    MD_REG(motorShutdownTemp, u8, 0x808, RW)            \
                                                        \
    MD_REG(mainEncoderStatus, u32, 0x809, RO)           \
    MD_REG(auxEncoderStatus, u32, 0x80A, RO)            \
    MD_REG(calibrationStatus, u32, 0x80B, RO)           \
    MD_REG(bridgeStatus, u32, 0x80C, RO)                \
    MD_REG(hardwareStatus, u32, 0x80D, RO)              \
    MD_REG(communicationStatus, u32, 0x80E, RO)         \
    MD_REG(homingStatus, u32, 0x80F, RO)                \
    MD_REG(motionStatus, u32, 0x810, RO)                \
    MD_REG(dcBusVoltage, f32, 0x811, RO)                \
    MD_REG(miscStatus, u32, 0x813, RO)                  \
    MD_REG(configStatus, u32, 0x814, RO)

namespace mab
{
    constexpr u32 MDCanIdMin = 10;
    constexpr u32 MDCanIdMax = 2000;

    enum class MdFrameId_E : u8
    {
        RESTART_LEGACY         = 0x13,
        WRITE_REGISTER_LEGACY  = 0x40,
        READ_REGISTER          = 0x41,
        WRITE_REGISTER         = 0x42,
        READ_REGISTER_CAN_2_0  = 0x43,
        WRITE_REGISTER_CAN_2_0 = 0x44,
        RESPONSE_LEGACY        = 0xA0,
        RESPONSE_QUICK         = 0xA0,
        RESPONSE_ERROR         = 0xA1
    };

    enum MdRegisterAccessErrorCode : i8
    {
        NONE         = 0,
        DEPRECATED   = -1,
        INVALID      = -2,
        UNKNOWN      = -3,
        OUT_OF_RANGE = -4,
        ACCESS       = -5,
    };

    /// @brief Quick response, sent by the MD after a successful quick (0x40) register write
    /// @details Fixed layout, independent of the registers that were written:
    /// [0] frame id (MdFrameId_E::RESPONSE_LEGACY), [1-2] quick status, [3] motor temperature,
    /// [4-7] main encoder position, [8-11] main encoder velocity, [12-15] motor torque,
    /// [16-19] output encoder position, [20-23] output encoder velocity.
    /// The MD appends the output encoder only in the encoder modes above STARTUP, so the frame is
    /// 16 bytes otherwise. When the write fails the MD does not respond at all.
    struct MdQuickResponse_S
    {
        u16  quickStatus           = 0;     // raw quick status bit field
        u8   motorTemperature      = 0;     // *C
        f32  mainEncoderPosition   = 0.0f;  // rad
        f32  mainEncoderVelocity   = 0.0f;  // rad/s
        f32  motorTorque           = 0.0f;  // Nm
        f32  outputEncoderPosition = 0.0f;  // rad, only when hasOutputEncoderData
        f32  outputEncoderVelocity = 0.0f;  // rad/s, only when hasOutputEncoderData
        bool hasOutputEncoderData  = false;
    };

    constexpr size_t MD_QUICK_RESPONSE_SIZE      = 24;
    constexpr size_t MD_QUICK_RESPONSE_BASE_SIZE = 16;  // without the output encoder

    /// @brief Deserialize the default response of the MD
    /// @details CANdle pads every response to a fixed length and drops the CAN DLC, so a 16 byte
    /// frame still arrives with zeros where the output encoder would be. A running encoder does
    /// not read exactly 0 on both position and velocity at once, so that pair stands for
    /// "not sent" and clears hasOutputEncoderData.
    /// @param frame Full response frame, starting with the frame id byte
    /// @param response Deserialized response, untouched on failure
    /// @return false when the frame is too short to hold the response
    inline bool deserializeMdQuickResponse(const std::vector<u8>& frame,
                                           MdQuickResponse_S&     response)
    {
        if (frame.size() < MD_QUICK_RESPONSE_BASE_SIZE)
            return false;

        const u8* data = frame.data();
        response       = MdQuickResponse_S{};
        std::memcpy(&response.quickStatus, data + 1, sizeof(response.quickStatus));
        response.motorTemperature = data[3];
        std::memcpy(&response.mainEncoderPosition, data + 4, sizeof(f32));
        std::memcpy(&response.mainEncoderVelocity, data + 8, sizeof(f32));
        std::memcpy(&response.motorTorque, data + 12, sizeof(f32));

        if (frame.size() < MD_QUICK_RESPONSE_SIZE)
            return true;

        f32 outputPosition = 0.0f;
        f32 outputVelocity = 0.0f;
        std::memcpy(&outputPosition, data + 16, sizeof(f32));
        std::memcpy(&outputVelocity, data + 20, sizeof(f32));
        if (outputPosition == 0.0f && outputVelocity == 0.0f)
            return true;

        response.outputEncoderPosition = outputPosition;
        response.outputEncoderVelocity = outputVelocity;
        response.hasOutputEncoderData  = true;
        return true;
    }

    enum class RegisterAccessLevel_E : u8
    {
        RO = 0,
        RW = (1 << 1),
        WO = (1 << 2)
    };

    enum class MDRegisterAddress_E : u16
    {
#define MD_REG(name, type, addr, access) name = addr,
        REGISTER_LIST REGISTER_LIST_DEV
#undef MD_REG
    };

    template <typename T>
    struct MDRegisterEntry_S
    {
      public:
        T value{};

        const RegisterAccessLevel_E m_accessLevel;
        const u16                   m_regAddress;
        const std::string_view      m_name;

      private:
        std::array<u8, sizeof(value) + sizeof(m_regAddress)> serializedBuffer;

      public:
        constexpr MDRegisterEntry_S(RegisterAccessLevel_E accessLevel,
                                    u16                   regAddress,
                                    std::string_view      name)
            : m_accessLevel(accessLevel), m_regAddress(regAddress), m_name(name)
        {
        }

        constexpr MDRegisterEntry_S(const MDRegisterEntry_S& otherReg)
            : m_accessLevel(otherReg.m_accessLevel),
              m_regAddress(otherReg.m_regAddress),
              m_name(otherReg.m_name)
        {
            value = otherReg.value;
        }

        MDRegisterEntry_S& operator=(T otherValue)
        {
            value = otherValue;

            return *this;
        }

        T operator=(MDRegisterEntry_S& reg)
        {
            return reg.value;
        }

        constexpr size_t getSize() const
        {
            return sizeof(T);
        }

        constexpr size_t getSerializedSize() const
        {
            return sizeof(T) + sizeof(m_regAddress);
        }

        const std::array<u8, sizeof(value) + sizeof(m_regAddress)>* getSerializedRegister()
        {
            // Frame layout <8bits per chunk> [LSB address, MSB address, Payload ...]
            std::memcpy(serializedBuffer.data(), &m_regAddress, sizeof(m_regAddress));
            std::memcpy(serializedBuffer.data() + sizeof(m_regAddress), &value, sizeof(value));

            return &serializedBuffer;
        }

        bool setSerializedRegister(std::vector<u8>& data)
        {
            // Frame layout <8bits per chunk> [LSB address, MSB address, Payload ...]
            if (data.size() < getSerializedSize() || data.data() == nullptr)
                return false;
            u16 addressFromSerial = 0;
            std::memcpy(&addressFromSerial, data.data(), sizeof(m_regAddress));
            if (addressFromSerial == m_regAddress)
            {
                std::memcpy(&value, data.data() + sizeof(m_regAddress), sizeof(value));
                if (data.size() > sizeof(m_regAddress) + sizeof(value))
                    data.erase(data.begin(), data.begin() + sizeof(m_regAddress) + sizeof(value));
                return true;
            }
            return false;
        }

        void clear()
        {
            if constexpr (std::is_class_v<T>)
                value = T();
            else
                memset(&value, 0, sizeof(value));
        }
    };
    template <typename T, size_t N>
    struct MDRegisterEntry_S<T[N]>
    {
        T value[N] = {};

        const RegisterAccessLevel_E m_accessLevel;
        const u16                   m_regAddress;
        const std::string_view      m_name;

      private:
        std::array<u8, sizeof(value) + sizeof(m_regAddress)> serializedBuffer;

      public:
        constexpr MDRegisterEntry_S(RegisterAccessLevel_E accessLevel,
                                    u16                   regAddress,
                                    std::string_view      name)
            : m_accessLevel(accessLevel), m_regAddress(regAddress), m_name(name)
        {
        }
        constexpr MDRegisterEntry_S(const MDRegisterEntry_S& otherReg)
            : m_accessLevel(otherReg.m_accessLevel),
              m_regAddress(otherReg.m_regAddress),
              m_name(otherReg.m_name)
        {
            static_assert(std::is_same_v<decltype(otherReg.value), decltype(value)>);
            std::memcpy(&value, &otherReg.value, sizeof(value));
        }

        // This is kinda unsafe due to c-array not passing size, use with caution
        MDRegisterEntry_S& operator=(T* otherValue)
        {
            memcpy(value, otherValue, N);

            return *this;
        }

        MDRegisterEntry_S& operator=(const T* otherValue)
        {
            memcpy(value, otherValue, N);

            return *this;
        }

        const T* operator=(MDRegisterEntry_S& reg) const
        {
            return value;
        }

        constexpr size_t getSize() const
        {
            return sizeof(T[N]);
        }

        constexpr size_t getSerializedSize() const
        {
            return sizeof(T[N]) + sizeof(m_regAddress);
        }

        const std::array<u8, sizeof(value) + sizeof(m_regAddress)>* getSerializedRegister()
        {
            // Frame layout <8bits per chunk> [LSB address, MSB address, Payload ...]
            std::memcpy(serializedBuffer.data(), &m_regAddress, sizeof(m_regAddress));
            std::memcpy(serializedBuffer.data() + sizeof(m_regAddress), value, sizeof(value));

            return &serializedBuffer;
        }

        bool setSerializedRegister(std::vector<u8>& data)
        {
            // Frame layout <8bits per chunk> [LSB address, MSB address, Payload ...]
            if (data.size() < getSerializedSize())
                return false;
            u16 addressFromSerial = 0;
            std::memcpy(&addressFromSerial, data.data(), sizeof(m_regAddress));
            if (addressFromSerial == m_regAddress)
            {
                std::memcpy(value, data.data() + sizeof(m_regAddress), sizeof(value));
                if (data.size() > sizeof(m_regAddress) + sizeof(value))
                    data.erase(data.begin(), data.begin() + sizeof(m_regAddress) + sizeof(value));
                return true;
            }
            return false;
        }
        void clear()
        {
            memset(&value, 0, sizeof(value));
        }
    };

    struct MDRegisters_S
    {
        RegisterAccessLevel_E const RO = RegisterAccessLevel_E::RO;
        RegisterAccessLevel_E const RW = RegisterAccessLevel_E::RW;
        RegisterAccessLevel_E const WO = RegisterAccessLevel_E::WO;
        template <class T>
        using regE_S = MDRegisterEntry_S<T>;

#define MD_REG(name, type, addr, access) regE_S<type> name = regE_S<type>(access, addr, #name);
        REGISTER_LIST
#undef MD_REG
        constexpr auto getAllRegisters()
        {
            return std::tie(
#define MD_REG(name, type, addr, access) , name
// Just a macro to remove empty argument, no fancy here
#define REMOVE_FIRST(X, ...)         __VA_ARGS__
#define EXPAND_AND_REMOVE_FIRST(...) REMOVE_FIRST(__VA_ARGS__)
                EXPAND_AND_REMOVE_FIRST(REGISTER_LIST)
#undef EXPAND_AND_REMOVE_FIRST
#undef REMOVE_FIRST
#undef MD_REG
            );
        }

        template <class F>
        void forEachRegister(F&& func)
        {
            std::apply([&](auto&&... regs) { (func(regs), ...); }, getAllRegisters());
        }

        template <class F>
        constexpr void compileTimeForEachRegister(F&& func)
        {
            std::apply([&](auto&&... regs) { (func(regs), ...); }, getAllRegisters());
        }
    };

}  // namespace mab
