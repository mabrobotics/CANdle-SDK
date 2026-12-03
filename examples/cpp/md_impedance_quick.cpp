#include <cmath>
#include <unistd.h>

#include "candle.hpp"
#include "MD.hpp"

// Slow impedance rotation driven entirely by the quick write frame (0x40).
//
// The regular write frame (0x42) answers with a bare acknowledge. The quick frame answers with the
// registers that were written echoed back, so a single transfer both sets the target and reports
// what the drive accepted. writeRegistersQuick() stores that echo back into the register entries
// it was given, overwriting the values that were just sent - this example uses that to detect a
// target the drive did not take verbatim.

int main()
{
    Logger log(Logger::ProgramLayer_E::TOP, "User Program");

    Logger::g_m_verbosity = Logger::Verbosity_E::VERBOSITY_1;

    mab::Candle* candle = mab::attachCandle(mab::CANdleDatarate_E::CAN_DATARATE_1M,
                                            mab::candleTypes::busTypes_t::USB);

    // Look for MAB devices present on the can network, stop at the first one (only one is used)
    auto ids = mab::MD::discoverMDs(candle, 10, 0x7FF, 1);
    if (ids.empty())
    {
        log.error("No MDs found!");
        mab::detachCandle(candle);
        return EXIT_FAILURE;
    }

    mab::MD md(ids[0], candle);
    if (md.init() != mab::MD::Error_t::OK)
    {
        log.error("Could not initialize MD %u!", ids[0]);
        mab::detachCandle(candle);
        return EXIT_FAILURE;
    }

    // Read the starting point and the impedance gains currently stored in the drive with the
    // regular read. All three registers fit in one request, so this is a single transfer.
    mab::MDRegisters_S& regs = md.m_mdRegisters;
    if (md.readRegisters(regs.position, regs.motorImpPidKp, regs.motorImpPidKd) !=
        mab::MD::Error_t::OK)
    {
        log.error("Could not read MD registers!");
        mab::detachCandle(candle);
        return EXIT_FAILURE;
    }

    const float startPosition = regs.position.value;
    const float impedanceKp   = regs.motorImpPidKp.value;
    const float impedanceKd   = regs.motorImpPidKd.value;

    log.info("Start position: %.3f rad", startPosition);
    log.info("Impedance gains read from the drive: kp = %.3f, kd = %.3f", impedanceKp, impedanceKd);

    // Motion mode resets every time the MD is disabled or times out, so it is set before enabling
    md.setMotionMode(mab::MdMode_E::IMPEDANCE);

    // Hold the current position first, so the drive does not jump to a stale target when enabled
    md.setTargetPosition(startPosition);

    // From this point on regular messages have to be sent, otherwise the watchdog disables the MD
    md.enable();

    constexpr float distance   = 2.0f * M_PI;  // one full rotation, relative to the start position
    constexpr u16   steps      = 1000;         // one step every 10 ms -> 10 s movement
    constexpr u32   stepTimeUs = 10'000;

    for (u16 i = 1; i <= steps; i++)
    {
        const float targetPosition = startPosition + distance * i / steps;

        regs.targetPosition = targetPosition;
        regs.targetVelocity = 0.0f;
        regs.motorImpPidKp  = impedanceKp;
        regs.motorImpPidKd  = impedanceKd;

        // One transfer sets the whole impedance target. On success, drive returns quickStatus,
        // motorTemperature, actuator position, velocity and torque.
        if (md.writeRegistersQuick(
                  regs.targetPosition, regs.targetVelocity, regs.motorImpPidKp, regs.motorImpPidKd)
                .second != mab::MD::Error_t::OK)
        {
            log.error("Quick write failed at step %u!", i);
            break;
        }

        // we already have these, so no need to make another call through CAN
        log.info("position: %.2f rad, velocity: %.2f rad/s, torque: %.2f Nm",
                 md.m_mdRegisters.position.value,
                 md.m_mdRegisters.velocity.value,
                 md.m_mdRegisters.torque.value);
        usleep(stepTimeUs);
    }

    md.disable();
    mab::detachCandle(candle);
    return EXIT_SUCCESS;
}
