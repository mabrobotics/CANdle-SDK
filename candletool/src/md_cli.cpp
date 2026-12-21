#include "md_cli.hpp"

#include "MD_strings.hpp"
#include "eds_selection.hpp"
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ios>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <filesystem>
#include <variant>
#include "MDCO.hpp"
#include "MDStatus.hpp"
#include "candle.hpp"
#include "logger.hpp"
#include "mab_types.hpp"
#include "manufacturer_data.hpp"
#include "md_types.hpp"
#include "mabFileParser.hpp"
#include "cfg_map.hpp"
#include "utilities.hpp"
#include "MDStatus.hpp"
#include "mini/ini.h"
#include "configHelpers.hpp"
#include "curl_handler.hpp"
#include "edsEntry.hpp"
#include "edsParser.hpp"
#include "flasher.hpp"
#include "md_update.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>

namespace mab
{
    /// @brief Run request LATENCY_SAMPLES times and log round trip time statistics
    /// (host -> USB -> CANdle -> CAN -> MD and back)
    template <typename F>
    static void measureLatency(Logger& log, const char* name, F request)
    {
        constexpr u32 LATENCY_SAMPLES = 1000;
        u32           samples[LATENCY_SAMPLES];  // us, successful transfers only
        u32           n = 0;
        for (u32 i = 0; i < LATENCY_SAMPLES; i++)
        {
            auto start = std::chrono::steady_clock::now();
            bool ok    = request();
            auto end   = std::chrono::steady_clock::now();
            // Failed transfers end on timeout, so they are excluded and only counted
            if (ok)
                samples[n++] =
                    std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        }
        if (n == 0)
        {
            log.error("%s: all %u transfers failed!", name, LATENCY_SAMPLES);
            return;
        }
        if (n < LATENCY_SAMPLES)
            log.warn("%s: %u of %u transfers failed, excluded from the results",
                     name,
                     LATENCY_SAMPLES - n,
                     LATENCY_SAMPLES);

        std::sort(samples, samples + n);
        double sum = 0;
        for (u32 i = 0; i < n; i++)
            sum += samples[i];
        double avg = sum / n;
        double var = 0;
        for (u32 i = 0; i < n; i++)
            var += (samples[i] - avg) * (samples[i] - avg);
        double stdDev = std::sqrt(var / n);
        u32    median = samples[n / 2];
        u32    p99    = samples[(n * 99 + 99) / 100 - 1];  // nearest-rank 99th percentile

        log.info("%s:", name);
        log.info("  avg %.0f us | median %u us | p99 %u us | min %u us | max %u us",
                 avg,
                 median,
                 p99,
                 samples[0],
                 samples[n - 1]);
        log.info("  jitter (std dev) %.1f us | rate @avg %.3f kHz | rate @p99 %.3f kHz",
                 stdDev,
                 avg > 0 ? 1'000.0 / avg : 0.0,
                 p99 > 0 ? 1'000.0 / p99 : 0.0);
    }

    /// @brief Measure round trip time of 1 and 4 register reads, and 1 and 4 register
    /// write + read cycles, the last one also with async API. Each sample sends the request to
    /// every drive, so with multiple drives the result is a full bus cycle. Blocking API waits for
    /// each drive's response before sending the next request, async API sends requests to all
    /// drives first and then collects the responses. Writes use current register values, so the
    /// drive state is not changed.
    /// @param quick Measure only the quick write frame (0x40) - 1 and 4 register writes
    static void testLatency(std::vector<MD>& mds, Logger& log, bool quick)
    {
        using Error_t = MD::Error_t;
        std::vector<MDRegisters_S> regs(mds.size());  // separate buffer for each drive

        // Run request for every drive, fail the sample if any drive fails
        auto forAll = [&](auto request)
        {
            return [&, request]()
            {
                for (size_t i = 0; i < mds.size(); i++)
                    if (!request(mds[i], regs[i]))
                        return false;
                return true;
            };
        };

        // CANdle packs up to FRAME_BUFFER_SIZE frames into one USB transfer, more pending requests
        // only wait for the next transfer and may time out, so collect responses at that limit
        constexpr size_t MAX_IN_FLIGHT = CANdleFrameAdapter::FRAME_BUFFER_SIZE;
        using Pending                  = std::vector<std::future<Error_t>>;
        auto forAllAsync               = [&](auto submit)
        {
            return [&, submit]()
            {
                Pending pending;
                pending.reserve(MAX_IN_FLIGHT);
                bool ok    = true;
                auto drain = [&]()
                {
                    for (auto& f : pending)
                        ok = f.get() == Error_t::OK && ok;
                    pending.clear();
                };
                for (size_t i = 0; i < mds.size(); i++)
                {
                    if (pending.size() + 2 > MAX_IN_FLIGHT)  // up to 2 requests per drive
                        drain();
                    submit(mds[i], regs[i], pending);
                }
                drain();
                return ok;
            };
        };

        if (quick)
        {
            // The quick write frame carries position, velocity, torque, quick status and motor
            // temperature back in its response, so one request is a whole control loop cycle
            measureLatency(
                log,
                "1 register quick write",
                forAll([](MD& md, MDRegisters_S& r)
                       { return md.writeRegisterQuick(r.targetVelocity).second == Error_t::OK; }));

            measureLatency(log,
                           "4 register quick write",
                           forAll(
                               [](MD& md, MDRegisters_S& r)
                               {
                                   return md.writeRegistersQuick(r.targetPosition,
                                                                 r.targetVelocity,
                                                                 r.targetTorque,
                                                                 r.motorImpPidKp)
                                              .second == Error_t::OK;
                               }));
            return;
        }

        // 1. Single register read
        measureLatency(log,
                       "1 register read",
                       forAll([](MD& md, MDRegisters_S& r)
                              { return md.readRegisters(r.mainEncoderPosition) == Error_t::OK; }));

        // 2. Typical feedback read in one request
        measureLatency(log,
                       "4 register read",
                       forAll(
                           [](MD& md, MDRegisters_S& r)
                           {
                               return md.readRegisters(r.quickStatus,
                                                       r.mainEncoderPosition,
                                                       r.mainEncoderVelocity,
                                                       r.motorTorque) == Error_t::OK;
                           }));

        // Write tests write back current values, so the drive state does not change
        for (size_t i = 0; i < mds.size(); i++)
        {
            if (mds[i].readRegisters(regs[i].targetPosition,
                                     regs[i].targetVelocity,
                                     regs[i].targetTorque,
                                     regs[i].motorImpPidKp) != Error_t::OK)
            {
                log.error("Could not read target registers of MD %u, skipping write tests!",
                          mds[i].m_canId);
                return;
            }
        }

        // 3. Minimal control loop cycle: write 1 register, then read 1 (two requests)
        measureLatency(log,
                       "1 register write + 1 register read",
                       forAll(
                           [](MD& md, MDRegisters_S& r)
                           {
                               return md.writeRegisters(r.targetVelocity) == Error_t::OK &&
                                      md.readRegisters(r.mainEncoderPosition) == Error_t::OK;
                           }));

        // 4. Typical control loop cycle: write 4 registers, then read 4 (two requests)
        measureLatency(log,
                       "4 register write + 4 register read",
                       forAll(
                           [](MD& md, MDRegisters_S& r)
                           {
                               return md.writeRegisters(r.targetPosition,
                                                        r.targetVelocity,
                                                        r.targetTorque,
                                                        r.motorImpPidKp) == Error_t::OK &&
                                      md.readRegisters(r.quickStatus,
                                                       r.mainEncoderPosition,
                                                       r.mainEncoderVelocity,
                                                       r.motorTorque) == Error_t::OK;
                           }));
        measureLatency(
            log,
            "async 4 register write + 4 register read",
            forAllAsync(
                [](MD& md, MDRegisters_S& r, Pending& p)
                {
                    p.push_back(md.writeRegistersAsync(
                        r.targetPosition, r.targetVelocity, r.targetTorque, r.motorImpPidKp));
                    p.push_back(md.readRegistersAsync(r.quickStatus,
                                                      r.mainEncoderPosition,
                                                      r.mainEncoderVelocity,
                                                      r.motorTorque));
                }));
    }

    MDCli::MDCli(CLI::App* rootCli, CANdleToolCtx_S ctx)
    {
        if (ctx.candleBranchVec.empty())
        {
            throw std::runtime_error("MDCli arguments can not be empty!");
        }
        auto  candleBuilder = ctx.candleBranchVec.at(0).candleBuilder;
        auto* mdCLi         = rootCli->add_subcommand("md", "MD commands.")->require_subcommand();
        const std::shared_ptr<canId_t> mdCanId = std::make_shared<canId_t>(100);
        auto*                          mdCanIdOption =
            mdCLi->add_option("-i,--id", *mdCanId, "CAN ID of the MD to interact with.");

        // Blink ============================================================================
        auto* blink =
            mdCLi->add_subcommand("blink", "Blink LEDs on MD drive.")->needs(mdCanIdOption);
        blink->callback(
            [this, candleBuilder, mdCanId]()
            {
                auto md = getMd(mdCanId, candleBuilder);
                if (md == nullptr)
                {
                    return;
                }
                md->blink();
                m_logger.success("MD is blinking!");
            });

        // Can ============================================================================
        auto* can = mdCLi
                        ->add_subcommand(
                            "can", "Configure CAN network parameters id, datarate and timeout.")
                        ->needs(mdCanIdOption)
                        ->require_option();

        CanOptions canOptions(can);

        can->callback(
            [this, candleBuilder, mdCanId, canOptions]()
            {
                auto md = getMd(mdCanId, candleBuilder);
                if (md == nullptr)
                {
                    return;
                }
                MDRegisters_S registers;
                // download current config from md
                if (md->readRegisters(registers.canID,
                                      registers.canBaudrate,
                                      registers.canWatchdog) != MD::Error_t::OK)

                {
                    m_logger.error("Could not get can registers from MD!");
                    return;
                }

                bool canChanged = false;

                if (!canOptions.optionsMap.at("id")->empty())
                {
                    // set new can id
                    registers.canID = *canOptions.canId;
                    canChanged      = true;
                }
                if (!canOptions.optionsMap.at("datarate")->empty())
                {
                    // set new can datarate
                    auto datarate = stringToData(*canOptions.datarate);
                    if (datarate.has_value())
                    {
                        registers.canBaudrate = dataToInt(datarate.value());
                        canChanged            = true;
                    }
                    else
                    {
                        m_logger.error(
                            "Invalid CAN datarate provided! Please specify one of the "
                            "following: [1M, 2M, 5M, 8M]");
                        return;
                    }
                }
                if (!canOptions.optionsMap.at("timeout")->empty())
                {
                    // set new can timeout
                    registers.canWatchdog = *canOptions.timeoutMs;
                    canChanged            = true;
                }
                // Exit if nothing changed
                if (!canChanged)
                {
                    m_logger.warn("No CAN parameters changed, skipping write!");
                }

                registers.runCanReinit = 1;  // Set flag to reinitialize CAN

                m_logger.info("New id: %d, datarate: %d, timeout: %d ms",
                              registers.canID.value,
                              registers.canBaudrate.value,
                              registers.canWatchdog.value);
                if (md->writeRegisters(registers.canID,
                                       registers.canBaudrate,
                                       registers.canWatchdog,
                                       registers.runCanReinit) != MD::Error_t::OK)
                {
                    m_logger.error("Could not write can registers to MD!");
                    return;
                }

                if (*canOptions.save)
                {
                    m_logger.info("Saving new CAN parameters to MD...");
                    usleep(1000'000);  // Wait for the MD to reinitialize CAN
                    auto newCanId              = std::make_shared<canId_t>(registers.canID.value);
                    auto newCandleBuilder      = std::make_shared<CandleBuilder>();
                    newCandleBuilder->datarate = std::make_shared<CANdleDatarate_E>(
                        intToData(registers.canBaudrate.value)
                            .value_or(CANdleDatarate_E::CAN_DATARATE_1M));
                    newCandleBuilder->pathOrId = candleBuilder->pathOrId;
                    newCandleBuilder->busType  = candleBuilder->busType;
                    md                         = nullptr;  // Reset the old MD instance
                    md                         = getMd(newCanId, newCandleBuilder);
                    if (md == nullptr)
                    {
                        return;
                    }
                    // Save the new can parameters to the MD
                    if (md->save() != MD::Error_t::OK)
                    {
                        m_logger.error("Could not save can parameters to MD!");
                        return;
                    }
                }
                m_logger.success("MD CAN parameters updated successfully!");
            });

        // candletool md calibration
        auto* calibration =
            mdCLi->add_subcommand("calibration", "Calibrate the MD drive.")->needs(mdCanIdOption);

        CalibrationOptions calibrationOptions(calibration);

        calibration->callback(
            [this, candleBuilder, mdCanId, calibrationOptions]()
            {
                auto md = getMd(mdCanId, candleBuilder);
                if (md == nullptr)
                    return;

                bool calibrationRequired = md->getCalibrationStatus().first.empty() ||
                                           md->getMainEncoderStatus().first.empty() ||
                                           md->getOutputEncoderStatus().first.empty();
                m_logger.info(
                    "Calibration requires about 20W of power, please ensure that the "
                    "power supply is sufficient! The motor will rotate during calibration. ");
                if (!calibrationRequired)
                    m_logger.warn(
                        "It appears the drive does not require a calibration. Are you sure you "
                        "want to proceed?");

                if (!userConfirm())
                {
                    m_logger.error("Calibration aborted by user!");
                    return;
                }

                MDRegisters_S registers;
                // Determine if setup error are present
                auto calibrationStatus = md->getCalibrationStatus();
                if (calibrationStatus.second != MD::Error_t::OK)
                {
                    m_logger.error("Could not get calibration status from MD!");
                    return;
                }
                bool setupError =
                    calibrationStatus.first.at(MDStatus::CalibrationStatusBits::ErrorSetup).isSet();
                if (setupError)
                {
                    m_logger.error(
                        "MD setup error present, please validate your configuration file!");
                    return;
                }

                // Determine if output encoder is present
                if (md->readRegisters(registers.auxEncoder) != MD::Error_t::OK)
                {
                    m_logger.error("Could not read auxilary encoder presence from MD!");
                    return;
                }
                // Determine types of calibration that will be performed
                bool doOnMainEncoder = true;
                bool doOnAuxEncoder  = true;

                if (*calibrationOptions.calibrationOfEncoder == "aux")
                    doOnMainEncoder = false;
                if (*calibrationOptions.calibrationOfEncoder == "main")
                    doOnAuxEncoder = false;

                // Resistance and inductance are measured by the main encoder calibration, the
                // aux one uses them, so they are cleared only when the main one runs
                if (*calibrationOptions.autodetect)
                {
                    if (!doOnMainEncoder)
                    {
                        m_logger.error("--autodetect needs the main encoder calibration");
                        return;
                    }
                    // Note: before fw 3.0.1 the drive measures them during every calibration
                    if (isVersionAtLeast(getMdFirmwareVersion(*md), 3, 0, 1))
                    {
                        registers.motorResistance = 0.f;
                        registers.motorInductance = 0.f;
                        if (md->writeRegisters(registers.motorResistance) != MD::Error_t::OK ||
                            md->writeRegisters(registers.motorInductance) != MD::Error_t::OK)
                        {
                            m_logger.error("Could not clear motor resistance and inductance!");
                            return;
                        }
                        m_logger.info("Motor resistance and inductance cleared");
                    }
                }

                // Perform main encoder calibration
                f32 calibrationTime = 40;  // seconds
                if (isVersionAtLeast(getMdFirmwareVersion(*md), 3, 0, 0))
                    calibrationTime = 16;

                // Wait up to calibrationTime, finish early once the "routine in progress" flag
                // has been seen and then cleared (older firmware never sets it -> full wait).
                // On success the drive then saves and resets: wait until it answers again,
                // no failed read within RESET_GRACE after the routine means no reset.
                // If the routine is still running at calibrationTime, keep waiting up to MAX_WAIT.
                auto waitForCalibration = [&](f32 calibrationTime)
                {
                    constexpr u32 ROUTINE_BIT =
                        1u << (u32)MDStatus::MiscStatusBits::WarnRoutineInProgress;
                    constexpr f32 RESET_GRACE = 1.0f;    // s
                    constexpr f32 MAX_WAIT    = 120.0f;  // s, guards against a stuck flag
                    bool          seenRunning = false;
                    bool          running     = false;
                    bool          seenReset   = false;
                    f32           doneAt      = -1.f;
                    f32           dt          = 0.25;
                    // drive resets after calibration, failed reads are expected -> mute them
                    md->setLogLevel(Logger::LogLevel_E::SILENT);
                    for (f32 t = 0.; t < MAX_WAIT; t += dt)
                    {
                        bool busy = running || doneAt >= 0.f;
                        if (t >= calibrationTime && !busy)
                            break;
                        m_logger.progress(fminf(t / (f32)calibrationTime, 0.99f));
                        usleep(dt * 1'000'000);
                        bool ok = md->readRegister(registers.miscStatus) == MD::Error_t::OK;
                        if (doneAt >= 0.f)
                        {
                            if (!ok)
                                seenReset = true;
                            else if (seenReset || t - doneAt >= RESET_GRACE)
                                break;
                            continue;
                        }
                        if (!ok)
                            continue;
                        running = registers.miscStatus.value & ROUTINE_BIT;
                        if (running)
                            seenRunning = true;
                        else if (seenRunning)
                            doneAt = t;
                    }
                    md->setLogLevel(std::nullopt);
                    m_logger.progress(1.0f);  // Ensure progress is at 100%
                };

                if (doOnMainEncoder)
                {
                    m_logger.info("Starting main encoder calibration...");
                    registers.runCalibrateCmd = 1;  // Set flag to run main encoder calibration
                    if (md->writeRegister(registers.runCalibrateCmd) != MD::Error_t::OK)
                        m_logger.error("Main encoder calibration failed!");

                    waitForCalibration(calibrationTime);

                    // Check if main encoder calibration was successful
                    auto mainEncoderStatus = md->getMainEncoderStatus();
                    if (mainEncoderStatus.second != MD::Error_t::OK)
                        return;
                    if (mainEncoderStatus.first.at(MDStatus::EncoderStatusBits::ErrorCalibration)
                            .isSet())
                        m_logger.error("Main encoder calibration failed!");
                    else
                        m_logger.success("Main encoder calibration completed!");
                }

                // Perform aux encoder calibration
                if (doOnAuxEncoder)
                {
                    if (!md->isMDError(md->readRegister(registers.auxEncoder)) &&
                        registers.auxEncoder.value == 0)
                    {
                        m_logger.info("Aux encoder not defined, stopping.");
                        return;
                    }

                    m_logger.info("Starting aux encoder calibration...");
                    // get gear ratio
                    if (md->readRegister(registers.motorGearRatio) != MD::Error_t::OK)
                    {
                        m_logger.error("Could not read gear ratio from MD!");
                        return;
                    }
                    if (md->readRegister(registers.motorPolePairs) != MD::Error_t::OK)
                    {
                        m_logger.error("Could not read pole pairs from MD!");
                        return;
                    }
                    // Calibrate
                    registers.runCalibrateAuxEncoderCmd = 1;
                    if (md->writeRegister(registers.runCalibrateAuxEncoderCmd) != MD::Error_t::OK)
                        return;

                    constexpr f32 heuristicAuxTimeScale = 0.068f;
                    f32 auxCalibrationTime = (1.f / registers.motorGearRatio.value) *
                                             registers.motorPolePairs.value * heuristicAuxTimeScale;
                    waitForCalibration(fmaxf(12.f, auxCalibrationTime));

                    // Check if aux encoder calibration was successful
                    auto auxEncoderStatus = md->getOutputEncoderStatus();
                    if (auxEncoderStatus.second != MD::Error_t::OK)
                    {
                        m_logger.error("Could not get calibration status from MD!");
                        return;
                    }
                    if (auxEncoderStatus.first.at(MDStatus::EncoderStatusBits::ErrorCalibration)
                            .isSet())
                    {
                        m_logger.error("Aux encoder calibration failed!");
                        return;
                    }
                    m_logger.success("Aux encoder calibration completed successfully!");
                }

                auto quickStatus = md->getQuickStatus().first;
                if (quickStatus.at(MDStatus::QuickStatusBits::CalibrationEncoderStatus))
                {
                    m_logger.error("Calibration failed!");
                    auto calibrationStatus = md->getCalibrationStatus().first;
                    if (calibrationStatus.at(
                            MDStatus::CalibrationStatusBits::ErrorOffsetCalibration))
                        m_logger.error("Offset calibration failed!");
                    if (calibrationStatus.at(MDStatus::CalibrationStatusBits::ErrorInductance))
                        m_logger.error("Inductance measurement failed!");
                    if (calibrationStatus.at(MDStatus::CalibrationStatusBits::ErrorResistance))
                        m_logger.error("Resistance measurement failed!");
                    if (calibrationStatus.at(
                            MDStatus::CalibrationStatusBits::ErrorPolePairDetection))
                        m_logger.error("Pole pair detection failed!");
                }
                if (quickStatus.at(MDStatus::QuickStatusBits::MainEncoderStatus) ||
                    quickStatus.at(MDStatus::QuickStatusBits::OutputEncoderStatus))
                {
                    m_logger.debug("Calibration failed at %s encoder error correction",
                                   quickStatus.at(MDStatus::QuickStatusBits::OutputEncoderStatus)
                                       ? "output"
                                       : "main");
                }
            });

        // Clear  =========================================================================
        auto* clear = mdCLi->add_subcommand("clear", "Clear MD drive errors and warnings.")
                          ->needs(mdCanIdOption);

        ClearOptions clearOptions(clear);

        clear->callback(
            [this, candleBuilder, mdCanId, clearOptions]()
            {
                auto md = getMd(mdCanId, candleBuilder);
                if (md == nullptr)
                {
                    return;
                }
                MDRegisters_S registers;

                if (*clearOptions.clearType == "warn" || *clearOptions.clearType == "all")
                {
                    m_logger.info("Clearing MD warnings...");
                    registers.runClearWarnings = 1;
                    if (md->writeRegisters(registers.runClearWarnings) != MD::Error_t::OK)
                    {
                        m_logger.error("Could not clear MD warnings!");
                        return;
                    }
                }
                if (*clearOptions.clearType == "err" || *clearOptions.clearType == "all")
                {
                    m_logger.info("Clearing MD errors...");
                    registers.runClearErrors = 1;
                    if (md->writeRegisters(registers.runClearErrors) != MD::Error_t::OK)
                    {
                        m_logger.error("Could not clear MD errors!");
                        return;
                    }
                }
                m_logger.success("MD errors and warnings cleared successfully!");
            });

        // Config  ===========================================================
        auto* config = mdCLi->add_subcommand("config", "Configure MD drive.")->require_subcommand();
        // Download configuration file
        auto* downloadConfig =
            config->add_subcommand("download", "Download configuration from MD drive.")
                ->needs(mdCanIdOption);

        ConfigOptions downloadConfigOptions(downloadConfig);

        downloadConfig->callback(
            [this, candleBuilder, mdCanId, downloadConfigOptions]()
            {
                auto md = getMd(mdCanId, candleBuilder);
                if (md == nullptr)
                {
                    return;
                }

                std::filesystem::path configFilePath = *downloadConfigOptions.configFile;
                if (configFilePath.empty())
                {
                    m_logger.error("Configuration file path is empty!");
                    return;
                }

                const version_ut fwVersion = getMdFirmwareVersion(*md);

                CfgValues_S cfg;
                for (size_t i = 0; i < CFG_MAP_SIZE; i++)
                {
                    if (CFG_MAP[i].mdReg == 0)
                        continue;
                    if (!isSupported(fwVersion, CFG_MAP[i].minFw))
                        continue;
                    std::optional<std::string> value = registerRead(*md, CFG_MAP[i].mdReg);
                    if (value.has_value())
                        cfg.value[i] = cfgFromRaw(CFG_MAP[i], value.value());
                }
                if (!cfgSave(configFilePath, cfg))
                    return;
                m_logger.success("Configuration downloaded successfully to %s",
                                 configFilePath.c_str());
            });

        // Upload configuration file
        auto* uploadConfig = config->add_subcommand("upload", "Upload configuration to MD drive.")
                                 ->needs(mdCanIdOption);

        ConfigOptions uploadConfigOptions(uploadConfig);

        uploadConfig->callback(
            [this, candleBuilder, mdCanId, uploadConfigOptions]()
            {
                auto md = getMd(mdCanId, candleBuilder);
                if (md == nullptr)
                {
                    m_logger.error("Could not connect to MD!");
                    return;
                }
                version_ut fwVersion = getMdFirmwareVersion(*md);

                std::filesystem::path configFilePath = *uploadConfigOptions.configFile;
                if (configFilePath.empty())
                {
                    m_logger.error("Configuration file path is empty!");
                    return;
                }

                // Allows using absolute paths, relative path to cwd (with `./`), relative path to
                // getMotorsConfigPath
                if (!configFilePath.is_absolute() && !configFilePath.string().starts_with("./") &&
                    !configFilePath.string().starts_with("../"))
                    configFilePath = getMotorsConfigPath() / configFilePath;

                CfgValues_S cfg;
                if (!cfgLoad(configFilePath, cfg))
                    return;

                for (size_t i = 0; i < CFG_MAP_SIZE; i++)
                {
                    const CfgMap_S& entry = CFG_MAP[i];
                    if (entry.mdReg == 0 || !cfgIsSet(entry, cfg.value[i]))
                        continue;
                    if (!isSupported(fwVersion, entry.minFw))
                    {
                        m_logger.warn("%s.%s needs firmware %u.%u.%u or later, skipping",
                                      entry.section,
                                      entry.key,
                                      entry.minFw.s.major,
                                      entry.minFw.s.minor,
                                      entry.minFw.s.revision);
                        continue;
                    }
                    // Note: before fw 3.0.1, motor resistance and inductance are Read only
                    if ((entry.mdReg == (u16)MDRegisterAddress_E::motorResistance ||
                         entry.mdReg == (u16)MDRegisterAddress_E::motorInductance) &&
                        !isVersionAtLeast(fwVersion, 3, 0, 1))
                    {
                        m_logger.warn("%s.%s is read only before firmware 3.0.1, skipping",
                                      entry.section,
                                      entry.key);
                        continue;
                    }
                    if (entry.mdReg == (u16)MDRegisterAddress_E::shuntResistance)
                    {
                        // Note: after fw 3.0, shuntResistance is Read only
                        if (isVersionAtLeast(fwVersion, 3, 0, 0))
                            continue;
                        // Legacy firmware reports MD20 as HD10 (5), every other board has 1 mOhm
                        MDRegisters_S regs;
                        if (md->readRegister(regs.legacyHardwareVersion) != MD::Error_t::OK)
                            m_logger.warn(
                                "Could not read hardware version, shunt resistance "
                                "is not checked");
                        else
                        {
                            const bool   isMd20   = regs.legacyHardwareVersion.value == 5;
                            const double expected = isMd20 ? 0.004 : 0.001;
                            const double shunt    = std::strtod(cfg.value[i].c_str(), nullptr);
                            if (std::abs(shunt - expected) > 1e-6)
                            {
                                m_logger.warn(
                                    "hardware.shunt resistance = %s, but %s hardware has %.3f "
                                    "ohm. Write it anyway?",
                                    cfg.value[i].c_str(),
                                    MDLegacyHwVersion_S::toReadable(
                                        regs.legacyHardwareVersion.value)
                                        .value_or("Unknown")
                                        .c_str(),
                                    expected);
                                if (!userConfirm())
                                {
                                    m_logger.error("Upload aborted by user!");
                                    return;
                                }
                            }
                        }
                    }
                    std::optional<std::string> raw = cfgToRaw(entry, cfg.value[i]);
                    if (!raw.has_value())
                    {
                        m_logger.error("Could not set value for %s.%s", entry.section, entry.key);
                        return;
                    }
                    if (registerWrite(*md, entry.mdReg, raw.value(), true))
                    {
                        const std::string source =
                            std::string(entry.section) + "." + entry.key + " = " + cfg.value[i];
                        char target[8];
                        std::snprintf(target, sizeof(target), "0x%03X", entry.mdReg);
                        cfgPrintWrite(m_logger, source, cfg.isDefault[i], target, raw.value());
                    }
                }

                if (md->save() != MD::Error_t::OK)
                {
                    m_logger.error("Could not save configuration!");
                    return;
                }
                m_logger.success("Uploaded configuration to the MD!");
            });

        // Reset configuration
        auto* factoryReset = config->add_subcommand("factory-reset", "Factory reset the MD drive.")
                                 ->needs(mdCanIdOption);
        factoryReset->callback(
            [this, candleBuilder, mdCanId]()
            {
                auto md = getMd(mdCanId, candleBuilder);
                if (md == nullptr)
                {
                    return;
                }
                m_logger.info(
                    "The factory reset, will erase the whole configuration from the drive, "
                    "including its CAN ID to 100 (0x64)! Proceed?");

                if (!userConfirm())
                {
                    m_logger.error("Factory Reset aborted by user!");
                    return;
                }
                MDRegisters_S registers;
                registers.runRestoreFactoryConfig = 1;  // Set flag to restore factory config
                if (md->writeRegister(registers.runRestoreFactoryConfig) != MD::Error_t::OK)
                {
                    m_logger.error("Could not restore factory configuration on MD!");
                    return;
                }
                m_logger.success("MD drive reset successfully!");
            });

        // Verify
        auto* verifyCfg =
            config->add_subcommand("verify", "Verifies config file using installed schema.");
        ConfigOptions verifyConfigOptions(verifyCfg);

        verifyCfg->callback(
            [this, verifyConfigOptions, ctx]()
            {
                const std::filesystem::path schemaPathSuf = "config/md_config_schema.ini";
                const std::filesystem::path schemaPath    = *ctx.packageEtcPath / schemaPathSuf;
                m_logger.debug("Looking at schema: %s", schemaPath.c_str());
                if (!std::filesystem::exists(schemaPath))
                {
                    m_logger.error("Schema does not exist here: %s", schemaPath.c_str());
                    m_logger.info("Please install candletool package properly.");
                    exit(1);
                }
                if (!std::filesystem::exists(*verifyConfigOptions.configFile))
                {
                    m_logger.error("Config file does not exist here: %s",
                                   (*verifyConfigOptions.configFile).c_str());
                    exit(1);
                }
                mINI::INIFile      schemaFile(schemaPath);
                mINI::INIStructure schemaStruct;
                if (!schemaFile.read(schemaStruct))
                {
                    m_logger.error("Error while loading schema file: %s", schemaPath.c_str());
                    exit(1);
                }
                CfgValues_S cfg;
                if (!cfgLoad(*verifyConfigOptions.configFile, cfg) || !cfgVerify(cfg, schemaStruct))
                    exit(1);
                m_logger.success("The config file is valid!");
            });

        // candletool md discover
        auto* discover      = mdCLi
                                  ->add_subcommand("discover",
                                                   "Discover MD drives on the"
                                                   " network.")
                                  ->excludes(mdCanIdOption);
        auto  discoverMinId = std::make_shared<canId_t>(10);
        auto  discoverMaxId = std::make_shared<canId_t>(1000);
        discover->add_option("--min-id", *discoverMinId, "Lowest CAN ID to scan.")
            ->capture_default_str()
            ->check(CLI::Range(10, 0x7FF));
        discover->add_option("--max-id", *discoverMaxId, "Highest CAN ID to scan (inclusive).")
            ->capture_default_str()
            ->check(CLI::Range(10, 0x7FF));
        auto discoverExpected = std::make_shared<u32>(0);
        discover->add_option("-e,--expected",
                             *discoverExpected,
                             "Stop scanning after N drives have been found (0 = scan all).");

        discover->callback(
            [this, candleBuilder, discoverMinId, discoverMaxId, discoverExpected]()
            {
                auto candleOpt = candleBuilder->build();
                if (!candleOpt.has_value())
                {
                    m_logger.error("Could not initialize Candle!");
                    return;
                }
                Candle* candle = candleOpt.value();
                if (*discoverMinId > *discoverMaxId)
                {
                    m_logger.error("--min-id must not be greater than --max-id!");
                    detachCandle(candle);
                    return;
                }

                // Scan in batches aligned to multiples of BATCH so the user sees progress
                constexpr u32 BATCH = 250;
                std::string   datarate =
                    datarateToStr(*(candleBuilder->datarate)).value_or("UNKNOWN");
                std::vector<canId_t> ids;
                for (u32 start = *discoverMinId; start <= *discoverMaxId;)
                {
                    u32 end = (start / BATCH + 1) * BATCH - 1;  // inclusive
                    if (end + 1 >= *discoverMaxId)
                        end = *discoverMaxId;
                    m_logger.info(
                        "Scanning ID range %u - %u at %s datarate", start, end, datarate.c_str());
                    u32  remaining = *discoverExpected > 0 ? *discoverExpected - ids.size() : 0;
                    auto found     = MD::discoverMDs(candle, start, end, remaining);
                    if (found.empty())
                        m_logger.info(" - None found");
                    ids.insert(ids.end(), found.begin(), found.end());
                    if (*discoverExpected > 0 && ids.size() >= *discoverExpected)
                    {
                        m_logger.info("Found %zu drive(s), stopping scan", ids.size());
                        break;
                    }
                    start = end + 1;
                }

                if (ids.empty())
                    m_logger.error("No MD found on the bus for data %s",
                                   datarateToStr(*(candleBuilder->datarate))
                                       .value_or("NOT A DATARATE")
                                       .c_str());
                detachCandle(candle);
            });

        // candletool md latency
        auto* latency =
            mdCLi
                ->add_subcommand("latency",
                                 "Measure communication round trip time of all drives on the bus "
                                 "tested together.")
                ->excludes(mdCanIdOption);
        auto latencyExpected = std::make_shared<u32>(0);
        latency->add_option("-e,--expected",
                            *latencyExpected,
                            "Stop scanning after N drives have been found (0 = scan all).");
        auto latencyQuick = std::make_shared<bool>(false);
        latency->add_flag("-q,--quick",
                          *latencyQuick,
                          "Measure only the quick write frame (0x40) - 1 and 4 register writes.");
        latency->callback(
            [this, candleBuilder, latencyExpected, latencyQuick]()
            {
                auto candleOpt = candleBuilder->build();
                if (!candleOpt.has_value())
                {
                    m_logger.error("Could not initialize Candle!");
                    return;
                }
                Candle* candle = candleOpt.value();

                m_logger.info("Scanning the bus for drives...");
                std::vector<canId_t> ids = MD::discoverMDs(candle, 10, 0x7FF, *latencyExpected);
                if (*latencyExpected > 0 && ids.size() < *latencyExpected)
                    m_logger.warn("Expected %u drive(s), found %zu", *latencyExpected, ids.size());

                std::vector<MD> mds;
                mds.reserve(ids.size());
                for (canId_t id : ids)
                {
                    mds.emplace_back(id, candle);
                    if (mds.back().init() != MD::Error_t::OK)
                    {
                        m_logger.error("Could not initialize MD %u!", id);
                        mds.pop_back();
                    }
                }
                if (mds.empty())
                {
                    m_logger.error("No MD to test!");
                    detachCandle(candle);
                    return;
                }

                m_logger.info(
                    "Measuring round trip time for %zu drive(s), 1000 samples per test...",
                    mds.size());
                testLatency(mds, m_logger, *latencyQuick);
                detachCandle(candle);
            });

        // candletool md save
        auto* save = mdCLi->add_subcommand("save", "Save MD drive configuration to flash memory.")
                         ->needs(mdCanIdOption);
        save->callback(
            [this, candleBuilder, mdCanId]()
            {
                auto md = getMd(mdCanId, candleBuilder);
                if (md == nullptr)
                {
                    return;
                }
                if (md->save() != MD::Error_t::OK)
                {
                    m_logger.error("Could not save MD configuration!");
                    return;
                }
                m_logger.success("MD configuration saved successfully!");
            });

        // Homing ==========================================================================
        // candletool md homing
        auto* homing =
            mdCLi->add_subcommand("homing", "Run the homing procedure.")->needs(mdCanIdOption);
        homing->callback(
            [this, candleBuilder, mdCanId]()
            {
                auto md = getMd(mdCanId, candleBuilder);
                if (md == nullptr)
                    return;
                MDRegisters_S& registers = md->m_mdRegisters;

                if (!isVersionAtLeast(getMdFirmwareVersion(*md), 3, 1, 0))
                {
                    m_logger.error("Homing requires MD firmware 3.1.0 or later!");
                    return;
                }
                if (md->isMDError(md->readRegisters(registers.homingMode,
                                                    registers.homingTorque,
                                                    registers.homingVelocity,
                                                    registers.homingMaxTravel)))
                    return;
                if (registers.homingMode.value == 0)
                {
                    m_logger.error("Homing mode (0x070) is DISABLED - configure homing first!");
                    return;
                }

                const f32 torqueLimit = registers.homingTorque.value;
                // The drive aborts on its own after 2x the ideal travel time, this is a backstop
                const u32 timeoutMs =
                    (u32)(3000.f * registers.homingMaxTravel.value /
                          (registers.homingVelocity.value > 0.f ? registers.homingVelocity.value
                                                                : 1.f)) +
                    2000;

                registers.runHoming.value = 1;
                if (md->isMDError(md->writeRegister(registers.runHoming)))
                {
                    md->disable();
                    return;
                }
                m_logger.info("Homing started, torque threshold %.2f Nm...", torqueLimit);

                constexpr u32 POLL_US     = 20'000;
                f32           maxTorque   = 0.f;
                bool          seenRunning = false;
                bool          timedOut    = false;
                u32           status      = 0;
                for (u32 elapsedMs = 0;; elapsedMs += POLL_US / 1000)
                {
                    usleep(POLL_US);
                    if (md->isMDError(
                            md->readRegisters(registers.homingStatus, registers.motorTorque)))
                        continue;

                    status        = registers.homingStatus.value;
                    const f32 trq = fabsf(registers.motorTorque.value);
                    if (trq > maxTorque)
                        maxTorque = trq;

                    constexpr u32 START_GRACE_MS = 500;
                    if (status & HOMING_IN_PROGRESS_BIT)
                        seenRunning = true;
                    else if (status != 0 && (seenRunning || elapsedMs > START_GRACE_MS))
                        break;

                    if (elapsedMs > timeoutMs)
                    {
                        timedOut = true;
                        break;
                    }
                }
                md->disable();

                m_logger << "- peak torque: " << std::fixed << std::setprecision(2) << maxTorque
                         << " Nm (threshold " << torqueLimit << " Nm)" << std::endl;

                if (timedOut)
                {
                    m_logger.error("Homing did not finish - the drive stopped responding!");
                    return;
                }
                if (status & HOMING_HOMED_BIT)
                {
                    m_logger.success("Homing completed, position zeroed.");
                    return;
                }
                m_logger.error("Homing failed: %s", homingStatusToString(status).c_str());
                if (maxTorque < torqueLimit)
                    m_logger.info(
                        "The hard stop was never reached - peak torque stayed %.2f Nm below the "
                        "%.2f Nm threshold. Lower the homing torque (0x073) or check the travel "
                        "range (0x071).",
                        torqueLimit - maxTorque,
                        torqueLimit);
            });

        // Info ============================================================================
        // candletool md info
        auto* info = mdCLi->add_subcommand("info", "Get information about the MD drive.")
                         ->needs(mdCanIdOption);
        info->callback(
            [this, candleBuilder, mdCanId]()
            {
                std::unique_ptr<MD, std::function<void(MD*)>> md = getMd(mdCanId, candleBuilder);
                MDRegisters_S                                 readableRegisters;

                md->setLogLevel(Logger::LogLevel_E::SILENT);
                auto readReadableRegs = [&]<typename T>(MDRegisterEntry_S<T>& reg)
                {
                    if (reg.m_accessLevel == RegisterAccessLevel_E::WO)
                        return;
                    auto fault = md->readRegisterWithExtResponse(reg);
                    if (fault.first == MD::Error_t::TRANSFER_FAILED)
                        m_logger.debug("Error while reading register %s", reg.m_name.data());
                    if constexpr (std::is_integral_v<decltype(reg.value)>)
                        m_logger.debug("Read register %s, Value: %d", reg.m_name.data(), reg.value);
                    else
                        m_logger.debug("Read register %s", reg.m_name.data());
                };

                readableRegisters.forEachRegister(readReadableRegs);
                mab::version_ut firmwareVersion = {{0, 0, 0, 0}};
                firmwareVersion.i               = readableRegisters.firmwareVersion.value;

                m_logger << std::fixed;
                m_logger << "Actuator `" << readableRegisters.motorName.value << "` at CAN ID "
                         << *mdCanId << " (0x" << std::hex << *mdCanId << "):" << std::dec
                         << std::endl;

                m_logger << "[Firmware]" << std::endl;
                m_logger << "- version: v" << (int)firmwareVersion.s.major << "."
                         << (int)firmwareVersion.s.minor << "." << (int)firmwareVersion.s.revision
                         << "." << firmwareVersion.s.tag << "_"
                         << readableRegisters.commitHash.value << "_"
                         << MDBuildDateValue_S::toReadable(readableRegisters.buildDate.value)
                                .value_or("Unknown")
                         << std::endl;

                if (isVersionAtLeast(firmwareVersion, 3, 1, 0))
                {
                    mab::version_ut bootloaderVersion = {{0, 0, 0, 0}};
                    bootloaderVersion.i               = readableRegisters.bootloaderVersion.value;
                    m_logger << "[Bootloader]" << std::endl;
                    m_logger << "- version: v" << (int)bootloaderVersion.s.major << "."
                             << (int)bootloaderVersion.s.minor << "."
                             << (int)bootloaderVersion.s.revision << "." << bootloaderVersion.s.tag
                             << "_" << readableRegisters.bootloaderHash.value << "_"
                             << MDBuildDateValue_S::toReadable(
                                    readableRegisters.bootloaderBuildDate.value)
                                    .value_or("Unknown")
                             << std::endl;
                }

                if (isVersionAtLeast(firmwareVersion, 3, 0, 0))
                {
                    m_logger << "[Driver]" << std::endl;
                    m_logger << "- type: "
                             << deviceTypeToCstring(
                                    (deviceType_E)readableRegisters.hardwareType.value)
                             << "_"
                             << MDDeviceRev_S::toReadable(readableRegisters.hardwareRev.value)
                                    .value_or("Unknown")
                             << "_"
                             << MDLegacyHwVersion_S::toReadable(
                                    readableRegisters.legacyHardwareVersion.value)
                                    .value_or("Unknown")
                             << std::endl;
                    // fixed-size char registers need not be terminated nor programmed
                    auto regString = [](const char* v, size_t n)
                    {
                        std::string s(v, strnlen(v, n));
                        for (char c : s)
                            if (!isprint((u8)c))
                                return std::string();
                        return s;
                    };
                    std::string batch = regString(readableRegisters.productionBatch.value,
                                                  sizeof(readableRegisters.productionBatch.value));
                    m_logger << "- batch: " << (batch.empty() ? "NONE" : batch) << std::endl;
                    // 12-byte MCU unique ID printed as hex
                    char uid[2 * sizeof(readableRegisters.uniqueID.value) + 1] = {0};
                    for (size_t i = 0; i < sizeof(readableRegisters.uniqueID.value); i++)
                        snprintf(uid + 2 * i, 3, "%02X", (u8)readableRegisters.uniqueID.value[i]);
                    m_logger << "- UID: " << uid << std::endl;
                    std::string manufactured =
                        regString(readableRegisters.productionDate.value,
                                  sizeof(readableRegisters.productionDate.value));
                    if (manufactured.size() >= 6)
                    {
                        manufactured.insert(4, ".").insert(2, ".");
                    }
                    else
                    {
                        manufactured = "NONE";
                    }
                    m_logger << "- manufactured: " << manufactured << std::endl;
                }
                else
                {
                    m_logger << "[Driver]" << std::endl;
                    m_logger << "- type (legacy): "
                             << MDLegacyHwVersion_S::toReadable(
                                    readableRegisters.legacyHardwareVersion.value)
                                    .value_or("Unknown")
                             << std::endl;
                }
                m_logger << "- shunt resistance: " << std::setprecision(1)
                         << readableRegisters.shuntResistance.value * 1000.f << " mOhm"
                         << std::endl;
                m_logger << "- GPIO mode: "
                         << MDUserGpioConfigurationValue_S::toReadable(
                                readableRegisters.userGpioConfiguration.value)
                                .value_or("OFF")
                         << std::endl;
                m_logger << "[CAN]" << std::endl;
                m_logger << "- datarate: " << readableRegisters.canBaudrate.value / 1000000 << " M"
                         << std::endl;
                m_logger << "- timeout: " << readableRegisters.canWatchdog.value << " ms"
                         << std::endl;

                m_logger << "[Actuator]" << std::endl;
                m_logger << "- gear ratio: " << std::setprecision(5)
                         << readableRegisters.motorGearRatio.value << "(~" << std::setprecision(0)
                         << 1.f / readableRegisters.motorGearRatio.value << ":1)" << std::endl;
                m_logger << "- pole pairs: "
                         << std::to_string(readableRegisters.motorPolePairs.value) << std::endl;
                m_logger << "- Kt: " << std::setprecision(4) << readableRegisters.motorKt.value
                         << " Nm/A" << " (KV: " << std::to_string(readableRegisters.motorKV.value)
                         << " rpm/V)" << std::endl;
                m_logger << std::fixed << "- R: " << std::setprecision(3)
                         << readableRegisters.motorResistance.value
                         << " Ohm (p-p: " << 2.f * readableRegisters.motorResistance.value
                         << " Ohm)" << std::endl;
                m_logger << std::fixed << "- L: " << std::setprecision(6)
                         << readableRegisters.motorInductance.value
                         << " H (p-p: " << 2.f * readableRegisters.motorInductance.value << " H)"
                         << std::endl;
                m_logger << "- torque bandwidth: " << readableRegisters.motorTorqueBandwidth.value
                         << " Hz" << std::endl;
                m_logger << "- max current: " << std::setprecision(1)
                         << readableRegisters.motorIMax.value << " A" << std::endl;
                m_logger << "- max motor temperature: "
                         << std::to_string(readableRegisters.motorShutdownTemp.value) << " *C"
                         << std::endl;
                m_logger << "- calibration mode: "
                         << MDMainEncoderCalibrationModeValue_S::toReadable(
                                readableRegisters.motorCalibrationMode.value)
                                .value_or("Unknown")
                         << std::endl;

                bool auxAsMain = readableRegisters.auxEncoder.value != 0 &&
                                 readableRegisters.auxEncoderMode.value ==
                                     (u8)MDAuxEncoderModeValue_S::toNumeric("MAIN").value();
                m_logger << "[MAIN encoder]" << std::endl;
                if (isVersionAtLeast(firmwareVersion, 3, 0, 0))
                {
                    m_logger << " - main encoder: "
                             << MDAuxEncoderValue_S::toReadable(readableRegisters.mainEncoder.value)
                                    .value_or("UNKNOWN")
                             << std::endl;
                }
                else
                {
                    m_logger << " - main encoder: "
                             << (readableRegisters.mainEncoder.value == 0
                                     ? (auxAsMain ? "Aux as MAIN" : "ONBOARD")
                                     : MDAuxEncoderValue_S::toReadable(
                                           readableRegisters.mainEncoder.value == 0)
                                           .value_or("Onboard or Legacy Aux in MAIN mode"))
                             << std::endl;
                }

                m_logger << "[AUX encoder]" << std::endl;
                m_logger << " - auxilary encoder: "
                         << MDAuxEncoderValue_S::toReadable(readableRegisters.auxEncoder.value)
                                .value_or("Unknown")
                         << std::endl;
                if (readableRegisters.auxEncoder.value != 0)
                {
                    m_logger << " - calibration mode: "
                             << MDAuxEncoderCalibrationModeValue_S::toReadable(
                                    readableRegisters.auxEncoderCalibrationMode.value)
                                    .value_or("Unknown")
                             << std::endl;
                    m_logger << " - operation mode: "
                             << MDAuxEncoderModeValue_S::toReadable(
                                    readableRegisters.auxEncoderMode.value)
                                    .value_or("Unknown")
                             << std::endl;
                    if (!auxAsMain)
                    {
                        m_logger << " - position: " << std::setprecision(2)
                                 << readableRegisters.auxEncoderPosition.value << " rad"
                                 << std::endl;
                        m_logger << " - velocity: " << std::setprecision(1)
                                 << readableRegisters.auxEncoderVelocity.value << " rad/s"
                                 << std::endl;
                        if (readableRegisters.auxEncoderMode.value ==
                            MDAuxEncoderModeValue_S::toNumeric("DUAL"))
                        {
                            m_logger << "[DUAL Encoder]" << std::endl;
                            m_logger << " - gear ratio (m/a): "
                                     << readableRegisters.dualEncoderTeethMain.value << "/"
                                     << readableRegisters.dualEncoderTeethAux.value << std::endl;
                            // The absolute range spans one full turn of the main gear wheel
                            const f32 absPositionMax =
                                2.f * M_PI * readableRegisters.dualEncoderTeethMain.value;
                            if (absPositionMax != 0.f)
                                m_logger << " - abs position: " << std::setprecision(2)
                                         << readableRegisters.dualEncoderAbsPosition.value
                                         << " rad, max: ~" << std::setprecision(2) << absPositionMax
                                         << ", " << std::setprecision(1)
                                         << (readableRegisters.dualEncoderAbsPosition.value /
                                             absPositionMax) *
                                                100.f
                                         << "%%" << std::endl;
                        }
                    }
                }

                m_logger << "[Motion]" << std::endl;
                m_logger << " - max torque: " << std::setprecision(2)
                         << readableRegisters.maxTorque.value << " Nm" << std::endl;
                m_logger << " - max acceleration: " << std::setprecision(2)
                         << readableRegisters.maxAcceleration.value << " rad/s^2" << std::endl;
                m_logger << " - max deceleration: " << std::setprecision(2)
                         << readableRegisters.maxDeceleration.value << " rad/s^2" << std::endl;
                m_logger << " - max velocity: " << std::setprecision(2)
                         << readableRegisters.maxVelocity.value << " rad/s" << std::endl;
                if (readableRegisters.positionLimitMin.value == 0.f &&
                    readableRegisters.positionLimitMax.value == 0.f)
                    m_logger << " - position limit: off" << std::endl;
                else
                {
                    m_logger << " - position limit min: " << std::setprecision(2)
                             << as_inf(readableRegisters.positionLimitMin.value) << " rad"
                             << std::endl;
                    m_logger << " - position limit max: " << std::setprecision(2)
                             << as_inf(readableRegisters.positionLimitMax.value) << " rad"
                             << std::endl;
                }

                if (isVersionAtLeast(firmwareVersion, 3, 1, 0))
                {
                    m_logger << "[Homing]" << std::endl;
                    m_logger << " - mode: "
                             << MDHomingModeValue_S::toReadable(readableRegisters.homingMode.value)
                                    .value_or("Unknown")
                             << std::endl;
                    m_logger << " - direction: "
                             << MDHomingDirValue_S::toReadable(readableRegisters.homingDir.value)
                                    .value_or("Unknown")
                             << std::endl;
                    m_logger << " - max travel: " << std::setprecision(2)
                             << readableRegisters.homingMaxTravel.value << " rad" << std::endl;
                    m_logger << " - velocity: " << std::setprecision(2)
                             << readableRegisters.homingVelocity.value << " rad/s" << std::endl;
                    m_logger << " - torque: " << std::setprecision(2)
                             << readableRegisters.homingTorque.value << " Nm" << std::endl;
                    m_logger << " - status: 0x" << std::hex << readableRegisters.homingStatus.value
                             << std::dec << " ("
                             << homingStatusToString(readableRegisters.homingStatus.value) << ")"
                             << std::endl;
                }

                m_logger << "[State]" << std::endl;
                m_logger << "- position: " << std::setprecision(2)
                         << readableRegisters.mainEncoderPosition.value << " rad" << std::endl;
                m_logger << "- velocity: " << std::setprecision(1)
                         << readableRegisters.mainEncoderVelocity.value << " rad/s" << std::endl;
                m_logger << "- torque: " << std::setprecision(2)
                         << readableRegisters.motorTorque.value << " Nm" << std::endl;
                m_logger << "- bus voltage: " << std::fixed << std::setprecision(1)
                         << readableRegisters.dcBusVoltage.value << " V" << std::endl;
                m_logger << "- driver temperature: " << std::fixed << std::setprecision(1)
                         << readableRegisters.mosfetTemperature.value << " *C" << std::endl;
                if (readableRegisters.motorTemperature.value > 0.)
                    m_logger << "- motor  temperature: " << std::fixed << std::setprecision(1)
                             << readableRegisters.motorTemperature.value << " *C" << std::endl;

                m_logger << std::endl;
                printStatusSummary(m_logger,
                                   {.mainEncoder   = readableRegisters.mainEncoderStatus.value,
                                    .auxEncoder    = readableRegisters.auxEncoderStatus.value,
                                    .calibration   = readableRegisters.calibrationStatus.value,
                                    .bridge        = readableRegisters.bridgeStatus.value,
                                    .hardware      = readableRegisters.hardwareStatus.value,
                                    .communication = readableRegisters.communicationStatus.value,
                                    .motion        = readableRegisters.motionStatus.value,
                                    .misc          = readableRegisters.miscStatus.value,
                                    .config        = readableRegisters.configStatus.value,
                                    .hasAuxEncoder = readableRegisters.auxEncoder.value != 0});
            });

        // Register =======================================================================
        auto* reg = mdCLi->add_subcommand("register", "Register operations for MD drive.")
                        ->needs(mdCanIdOption)
                        ->require_subcommand();

        // candletool md register read
        auto regRead = reg->add_subcommand("read", "Read register value.");

        RegisterReadOption regReadOptions(regRead);
        auto               regType = std::make_shared<std::string>();
        regRead->add_option("-t,--type",
                            *regType,
                            "Type of a register not listed by candletool, read by its address: "
                            "u8, i8, u16, i16, u32, i32, f32 or char[N] (eg. \"char[24]\")");

        regRead->callback(
            [this, candleBuilder, mdCanId, regReadOptions, regType]()
            {
                std::string result      = "Failed to read";
                auto        md          = getMd(mdCanId, candleBuilder);
                u16         address     = 0x0;
                std::string registerStr = *(regReadOptions.registerAddressOrName);
                if (md == nullptr)
                {
                    return;
                }
                if (std::string("0x").compare(registerStr.substr(0, 2)) == 0)
                {
                    address = std::stoll(registerStr, nullptr, 16);
                    if (address == 0x0)
                    {
                        m_logger.error("Could not find provided register!");
                        return;
                    }
                    if (!regType->empty())
                        result = registerReadRaw(*md, address, *regType).value_or(result);
                    else
                    {
                        MDRegisters_S regs;
                        bool          listed = false;
                        regs.forEachRegister([&]<typename T>(MDRegisterEntry_S<T> reg)
                                             { listed |= reg.m_regAddress == address; });
                        if (!listed)
                        {
                            m_logger.error(
                                "Register 0x%04X is not listed, provide its type with --type",
                                address);
                            return;
                        }
                        result = registerRead(*md, address).value_or(result);
                    }
                }
                else
                {
                    MDRegisters_S regs;
                    auto          findAddressByName = [&]<typename T>(MDRegisterEntry_S<T> reg)
                    {
                        if (registerStr.compare(reg.m_name) == 0)
                            address = reg.m_regAddress;
                    };
                    regs.forEachRegister(findAddressByName);
                    if (address != 0x0)
                    {
                        result = registerRead(*md, address).value_or(result);
                    }
                    else
                    {
                        m_logger.error("Could not find provided register!");
                        return;
                    }
                }
                m_logger.success(
                    "Register %s has a value of %s", registerStr.c_str(), result.c_str());
            });

        // candletool md register write
        auto regWrite = reg->add_subcommand("write", "Write register value to MD");

        RegisterWriteOption registerWriteOption(regWrite);

        regWrite->callback(
            [this, candleBuilder, mdCanId, registerWriteOption]()
            {
                auto        md           = getMd(mdCanId, candleBuilder);
                std::string resultBefore = "0";
                std::string resultAffter = "0";
                u16         address      = 0x0;
                std::string registerStr  = *(registerWriteOption.registerAddressOrName);
                bool        isWriteOnly  = false;

                if (md == nullptr)
                {
                    return;
                }
                if (std::string("0x").compare(registerStr.substr(0, 2)) == 0)
                {
                    MDRegisters_S regs;
                    address = std::stoll(registerStr, nullptr, 16);
                    // Is write-only check
                    auto isWriteOnlyFunc = [&]<typename T>(MDRegisterEntry_S<T> reg)
                    {
                        if (reg.m_regAddress == address)
                        {
                            isWriteOnly = reg.m_accessLevel == RegisterAccessLevel_E::WO;
                        }
                    };
                    regs.forEachRegister(isWriteOnlyFunc);

                    if (address != 0x0 && !isWriteOnly)
                        resultBefore = registerRead(*md, address).value_or(resultBefore);
                    else if (address != 0x0 && isWriteOnly)
                        m_logger.info("Skipping read check for read-only variable...");
                    else
                    {
                        m_logger.error("Could not find provided register!");
                        return;
                    }
                }
                else
                {
                    MDRegisters_S regs;
                    auto          findAddressByName = [&]<typename T>(MDRegisterEntry_S<T> reg)
                    {
                        if (registerStr.compare(reg.m_name) == 0)
                        {
                            address     = reg.m_regAddress;
                            isWriteOnly = reg.m_accessLevel == RegisterAccessLevel_E::WO;
                        }
                    };
                    regs.forEachRegister(findAddressByName);
                    if (address != 0x0 && !isWriteOnly)
                    {
                        m_logger.info("Is RO - %u", isWriteOnly);
                        resultBefore = registerRead(*md, address).value_or(resultBefore);
                    }
                    else if (address != 0x0 && isWriteOnly)
                        m_logger.debug("Skipping read check for read-only variable...");
                    else
                    {
                        m_logger.error("Could not find provided register!");
                        return;
                    }
                }
                if (registerWrite(*md, address, *registerWriteOption.registerValue) == false)
                {
                    m_logger.error("Could not parse value to the MD register!");
                }
                if (!isWriteOnly)
                {
                    resultAffter = registerRead(*md, address).value_or("Failed to read");
                    m_logger.success(
                        "Written value to the register %s which had a value of %s, and now has a "
                        "value "
                        "of %s",
                        registerStr.c_str(),
                        resultBefore.c_str(),
                        resultAffter.c_str());
                }
                else
                {
                    m_logger.debug("Skipping read check for read-only variable...");
                    m_logger.success("Writen value to write-only register %s", registerStr.c_str());
                }
            });
        // candletool md reset
        mdCLi->add_subcommand("reset", "Reboot the MD drive")
            ->callback(
                [this, candleBuilder, mdCanId]()
                {
                    auto md = getMd(mdCanId, candleBuilder);
                    if (md == nullptr)
                    {
                        return;
                    }
                    md->reset();
                    m_logger.success("MD drive reset");
                });

        // Test
        auto* test = mdCLi->add_subcommand("test", "Test the MD drive movement.")
                         ->needs(mdCanIdOption)
                         ->require_subcommand();

        // candletool md test absolute
        auto* absolute =
            test->add_subcommand("absolute", "Move to target utilizing trapezoidal profile")
                ->require_option();
        MoveTestOptions absoluteTestOptions(absolute);

        absolute->callback(
            [this, candleBuilder, mdCanId, absoluteTestOptions]()
            {
                auto md = getMd(mdCanId, candleBuilder);
                if (md == nullptr)
                {
                    return;
                }
                if (md->isMDError(md->readRegister(md->m_mdRegisters.maxVelocity)))
                    return;
                f32 targetVelocity = md->m_mdRegisters.maxVelocity.value * 0.5f;
                if (md->isMDError(md->setTargetPosition(*absoluteTestOptions.target)))
                    return;
                if (md->isMDError(md->setTargetVelocity(targetVelocity)))
                    return;
                if (md->isMDError(md->setMotionMode(mab::MdMode_E::POSITION_PROFILE)))
                    return;
                if (md->isMDError(md->enable()))
                    return;

                while (!(md->getQuickStatus()
                             .first.at(MDStatus::QuickStatusBits::TargetPositionReached)
                             .isSet()))
                {
                    m_logger.info("Position: %4.2f", md->getPosition().first);
                    usleep(50'000);
                }
                md->disable();
                m_logger.info("TARGET REACHED!");
            });

        // candletool md test relative
        auto* relative =
            test->add_subcommand("relative", "Move relative to current position")->require_option();

        MoveTestOptions relativeTestOptions(relative);

        relative->callback(
            [this, candleBuilder, mdCanId, relativeTestOptions]()
            {
                auto md = getMd(mdCanId, candleBuilder);
                if (md == nullptr)
                {
                    return;
                }
                if (*relativeTestOptions.target > 10.0f)
                    *relativeTestOptions.target = 10.0f;
                else if (*relativeTestOptions.target < -10.0f)
                    *relativeTestOptions.target = -10.0f;

                md->setMotionMode(mab::MdMode_E::IMPEDANCE);
                f32 pos = md->getPosition().first;
                md->setTargetPosition(pos);
                *relativeTestOptions.target += pos;
                md->enable();

                for (f32 t = 0.f; t < 1.f; t += 0.001f)
                {
                    f32 target = std::lerp(pos, *relativeTestOptions.target, t);
                    md->setTargetPosition(target);
                    m_logger.info("Position: %4.2f, Velocity: %4.1f",
                                  md->getPosition().first,
                                  md->getVelocity().first);
                }

                md->disable();
                m_logger.success("Movement ended.");
            });

        // candletool md test velocity
        auto* velocity =
            test->add_subcommand("velocity", "Move with set velocity, using velocity profile")
                ->require_option();

        MoveTestOptions velocityTestOptions(velocity);

        velocity->callback(
            [this, candleBuilder, mdCanId, velocityTestOptions]()
            {
                auto md = getMd(mdCanId, candleBuilder);
                if (md == nullptr)
                {
                    return;
                }

                md->setMotionMode(mab::MdMode_E::VELOCITY_PROFILE);
                md->enable();

                while (1)
                {
                    md->setTargetVelocity(*velocityTestOptions.target);
                    m_logger.info("Velocity: %4.1f", md->getVelocity().first);
                    usleep(30000);
                }

                md->disable();
                m_logger.success("Movement ended.");
            });

        // md test encoder
        auto* encoderTest =
            test->add_subcommand("encoder", "Test encoder accuracy")->require_option();

        EncoderTestOptions encoderTestOptions(encoderTest);

        encoderTest->callback(
            [this, candleBuilder, mdCanId, encoderTestOptions]()
            {
                auto md = getMd(mdCanId, candleBuilder);
                if (md == nullptr)
                    return;
                bool testMain = true;
                if (*encoderTestOptions.encoder == "aux")
                    testMain = false;

                auto& regs = md->m_mdRegisters;
                if (testMain)
                {
                    regs.runTestMainEncoderCmd = true;
                    md->writeRegister(regs.runTestMainEncoderCmd);
                }
                else
                {
                    md->readRegister(regs.auxEncoder);
                    if (regs.auxEncoder.value == 0)
                    {
                        m_logger.warn("Cannot start Aux encoder test. There is no Aux encoder!");
                        return;
                    }
                    md->m_mdRegisters.runTestAuxEncoderCmd = true;
                    md->writeRegister(md->m_mdRegisters.runTestAuxEncoderCmd);
                }

                // Wait testTime, then keep waiting while the "routine in progress" flag is set
                constexpr u32 ROUTINE_BIT = 1u
                                            << (u32)MDStatus::MiscStatusBits::WarnRoutineInProgress;
                f32           testTime    = 12;
                f32           maxWait     = 60;
                f32           dt          = 0.25;
                f32           t           = 0.f;
                for (; t < maxWait; t += dt)
                {
                    m_logger.progress(t < testTime ? t / testTime : 1.f);
                    usleep(dt * 1'000'000);
                    if (t < testTime)
                        continue;
                    if (md->readRegister(regs.miscStatus) != MD::Error_t::OK ||
                        !(regs.miscStatus.value & ROUTINE_BIT))
                        break;
                }
                m_logger.progress(1.);
                if (t >= maxWait)
                    m_logger.warn("Encoder test still in progress after %.0f s", maxWait);
                md->disable();
                if (testMain)
                    md->readRegisters(regs.calMainEncoderMaxE, regs.calMainEncoderStdDev);
                else
                    md->readRegisters(regs.calAuxEncoderMaxE, regs.calAuxEncoderStdDev);
                m_logger.info("Test Completed");
                m_logger.info("[%s Encoder]", testMain ? "Main" : "Aux");
                m_logger.info(
                    " - error stddev: %.4f rad",
                    testMain ? regs.calMainEncoderStdDev.value : regs.calAuxEncoderStdDev.value);
                m_logger.info(
                    " - error max: %.4f rad",
                    testMain ? regs.calMainEncoderMaxE.value : regs.calAuxEncoderMaxE.value);
            });

        // candletool md update
        auto* update =
            mdCLi->add_subcommand("update", "Update firmware on MD drive.")->needs(mdCanIdOption);
        UpdateOptions updateOptions(update);

        update->callback(
            [this, candleBuilder, mdCanId, updateOptions, ctx]()
            {
                const UpdateOptions&   o      = updateOptions;
                const mdUpdate::Target target = {
                    *mdCanId,
                    *o.recovery ? mdUpdate::Drive_E::BOOTLOADER : mdUpdate::Drive_E::MD,
                    candleBuilder,
                    *ctx.packageEtcPath};

                if (!o.readStorage->empty())
                {
                    mdUpdate::readStorage(target, *o.readStorage);
                    return;
                }

                if (*o.forceErase)
                {
                    m_logger.info(
                        "The force-erase will erase the whole configuration from the drive, "
                        "including bootloader configuration. Drives' ID will be set default "
                        "100 (0x64)! Proceed?");
                    if (!userConfirm())
                        return m_logger.error("Factory Reset aborted by user!");
                    mdUpdate::eraseConfig(target);
                    return;
                }

                std::filesystem::path file = *o.pathToMabFile;
                if (!file.empty())
                    m_logger.info("Overriding download of file. Using local provided path.");
                else
                {
                    version_ut version = {.i = 0};
                    const bool latest  = *o.fwVersion == "latest";
                    if (!latest && !mdUpdate::parseVersion(*o.fwVersion, &version))
                        return m_logger.error(
                            "Please provide version of fw (X.Y.Z) or \"latest\" keyword in the "
                            "argument! For example candletool md update latest");
                    if (!latest && version.s.major < 3)
                    {
                        if (*o.otherVariant)
                            return m_logger.error(
                                "Switching between MD and MDCO firmware requires firmware >= "
                                "3.0.0! Refer to "
                                "https://mabrobotics.github.io/MD80-x-CANdle-Documentation "
                                "Downloads section, for manual procedure of migration between MD "
                                "Protocol and CANOpen.");
                        mdUpdate::flashLegacy(target, *o.fwVersion);
                        return;
                    }
                    auto downloaded =
                        mdUpdate::download(*o.fwVersion,
                                           *o.otherVariant ? MabFileParser::Variant_E::MDCO
                                                           : MabFileParser::Variant_E::MD);
                    if (!downloaded)
                        return;
                    file = *downloaded;
                }
                mdUpdate::flash(target, file);
            });
        // Version
        auto* version = mdCLi->add_subcommand("version", "Check version of the MD device.")
                            ->needs(mdCanIdOption);
        ;

        version->callback(
            [this, candleBuilder, mdCanId]()
            {
                auto md = getMd(mdCanId, candleBuilder);
                if (md == nullptr)
                {
                    return;
                }
                MDRegisters_S regs;
                if (md->readRegisters(regs.firmwareVersion, regs.legacyHardwareVersion) !=
                    MD::Error_t::OK)
                {
                    m_logger.error("Could not read fw and hw versions!");
                    return;
                }
                version_ut fwVersion;
                fwVersion.i = regs.firmwareVersion.value;
                m_logger.info("FW version: %d.%d.%d(%c)",
                              fwVersion.s.major,
                              fwVersion.s.minor,
                              fwVersion.s.revision,
                              fwVersion.s.tag);
                m_logger.info("Legacy hardware version: %s",
                              MDLegacyHwVersion_S::toReadable(regs.legacyHardwareVersion.value)
                                  .value_or("Unknown")
                                  .c_str());
            });
        // Zero
        auto* zero = mdCLi->add_subcommand("zero", "Zero the drive's position (encoder).")
                         ->needs(mdCanIdOption);
        ;

        zero->callback(
            [this, candleBuilder, mdCanId]()
            {
                auto md = getMd(mdCanId, candleBuilder);
                if (md == nullptr)
                {
                    return;
                }
                if (md->zero() == MD::Error_t::OK)
                {
                    m_logger.success("Successfully zeroed MD!");
                }
                else
                {
                    m_logger.error("Failed to zero MD!");
                }
            });
    }

    std::unique_ptr<MD, std::function<void(MD*)>> MDCli::getMd(
        const std::shared_ptr<canId_t>             mdCanId,
        const std::shared_ptr<const CandleBuilder> candleBuilder)
    {
        auto candle = candleBuilder->build().value_or(nullptr);
        candle->init();
        if (candle == nullptr)
        {
            return (nullptr);
        }
        std::function<void(MD*)> deleter = [candle](MD* ptr)
        {
            delete ptr;
            detachCandle(candle);
        };
        auto md = std::unique_ptr<MD, std::function<void(MD*)>>(new MD(*mdCanId, candle), deleter);
        if (md->init() == MD::Error_t::OK)
            return md;
        else
        {
            m_logger.error("Could not connect to MD!");
            return nullptr;
        }
    }

    bool MDCli::registerWrite(MD& md, u16 regAdress, const std::string& value, bool quiet)
    {
        std::string trimmedValue = trim(value);

        MDRegisters_S                             regs;
        std::variant<int64_t, float, std::string> regValue;
        bool                                      foundRegister      = false;
        bool                                      registerCompatible = false;
        bool                                      written            = false;

        // Check if the value is a string or a number
        if (trimmedValue.find_first_not_of("-+0123456789.eEf") == std::string::npos)
        {
            /// Check if the value is a float (also in scientific notation) or an integer
            if (trimmedValue.find_first_of(".eE") != std::string::npos)
                regValue = std::stof(value);
            else
                regValue = std::stoll(value);
        }
        else
        {
            regValue = trimmedValue;
        }

        auto setRegValueByAdress = [&]<typename T>(MDRegisterEntry_S<T> reg)
        {
            if (reg.m_regAddress == regAdress)
            {
                foundRegister = true;
                if constexpr (std::is_arithmetic<T>::value)
                {
                    registerCompatible = true;
                    if (std::holds_alternative<int64_t>(regValue))
                        reg.value = std::get<int64_t>(regValue);
                    else if (std::holds_alternative<float>(regValue))
                        reg.value = std::get<float>(regValue);
                    else
                    {
                        m_logger.error("Invalid value %s for register 0x%04X",
                                       trimmedValue.c_str(),
                                       reg.m_regAddress);
                        return;
                    }

                    auto result = md.writeRegisters(reg);

                    if (result != MD::Error_t::OK)
                    {
                        m_logger.error("Failed to write register 0x%04X", reg.m_regAddress);
                        return;
                    }
                    written = true;
                    if (!quiet)
                        m_logger.success("Writing register %s successful!", reg.m_name.data());
                }
                else if constexpr (std::is_same<std::decay_t<T>, char*>::value)
                {
                    registerCompatible = true;
                    std::string_view strV;
                    if (std::holds_alternative<std::string>(regValue))
                        strV = std::get<std::string>(regValue).c_str();
                    else
                    {
                        m_logger.error("Invalid value type for register 0x%04X", reg.m_regAddress);
                        return;
                    }

                    if (strV.length() >= sizeof(reg.value))  // room for the terminating NUL
                    {
                        m_logger.error("Value too long for register 0x%04X", reg.m_regAddress);
                        return;
                    }

                    std::copy(strV.data(), strV.data() + strV.length(), reg.value);

                    auto result = md.writeRegisters(reg);

                    if (result != MD::Error_t::OK)
                    {
                        m_logger.error("Failed to write register 0x%04X", reg.m_regAddress);
                        return;
                    }
                    written = true;
                    if (!quiet)
                        m_logger.success("Writing register %s successful!", reg.m_name.data());
                }
            }
        };
        regs.forEachRegister(setRegValueByAdress);
        if (!foundRegister)
        {
            m_logger.error("Register 0x%04X not found", regAdress);
            return false;
        }
        if (!registerCompatible)
        {
            m_logger.error(
                "Register 0x%04X not compatible with value %s", regAdress, value.c_str());
            return false;
        }
        return written;
    }

    std::optional<std::string> MDCli::registerRead(MD& md, u16 regAdress)
    {
        std::optional<std::string> registerStringValue;
        MDRegisters_S              regs;
        std::string                nameOfRegister   = "NULL";
        auto                       getValueByAdress = [&]<typename T>(MDRegisterEntry_S<T> reg)
        {
            if (reg.m_regAddress == regAdress)
            {
                nameOfRegister = reg.m_name;
                if constexpr (std::is_arithmetic_v<T>)
                {
                    auto result = md.readRegister(reg);
                    if (result != MD::Error_t::OK)
                    {
                        m_logger.error("Failed to read register 0x%04X", regAdress);
                        return false;
                    }
                    std::string value = std::to_string(reg.value);
                    // to_string keeps 6 decimals, too few for small values like inductance
                    if constexpr (std::is_floating_point_v<T>)
                    {
                        char buffer[32];
                        std::snprintf(buffer, sizeof(buffer), "%.7g", (double)reg.value);
                        value = buffer;
                    }
                    registerStringValue = value;  // Store the value in the result
                    m_logger.success(
                        "Register %s value = %s", nameOfRegister.c_str(), value.c_str());
                    return true;
                }
                else if constexpr (std::is_same<std::decay_t<T>, char*>::value)
                {
                    auto result = md.readRegisters(reg);
                    if (result != MD::Error_t::OK)
                    {
                        m_logger.error("Failed to read register 0x%04X", regAdress);
                        return false;
                    }
                    const char* value   = reg.value;
                    registerStringValue = std::string(value);  // Store the value in the result
                    m_logger.success("Register %s value = %s", nameOfRegister.c_str(), value);
                    return true;
                }
            }
            return false;
        };
        regs.forEachRegister(getValueByAdress);
        return registerStringValue;
    }

    std::optional<std::string> MDCli::registerReadRaw(MD&                md,
                                                      u16                regAdress,
                                                      const std::string& type)
    {
        // Largest value fitting a CAN FD frame next to the header and the address, one more
        // char keeps the string terminated
        union
        {
            u8   u8v;
            i8   i8v;
            u16  u16v;
            i16  i16v;
            u32  u32v;
            i32  i32v;
            f32  f32v;
            char str[61];
        } value = {};

        size_t       size   = 0;
        unsigned int length = 0;
        if (type == "u8" || type == "i8")
            size = 1;
        else if (type == "u16" || type == "i16")
            size = 2;
        else if (type == "u32" || type == "i32" || type == "f32")
            size = 4;
        else if (sscanf(type.c_str(), "char[%u]", &length) == 1 && length > 0 &&
                 length < sizeof(value.str))
            size = length;
        else
        {
            m_logger.error(
                "Unknown register type %s! Use u8, i8, u16, i16, u32, i32, f32 or "
                "char[N] with N up to %u",
                type.c_str(),
                (unsigned int)sizeof(value.str) - 1);
            return std::nullopt;
        }

        if (md.readRegisterRaw(regAdress, (u8*)&value, size) != MD::Error_t::OK)
        {
            m_logger.error("Failed to read register 0x%04X", regAdress);
            return std::nullopt;
        }

        if (type == "u8")
            return std::to_string(value.u8v);
        if (type == "i8")
            return std::to_string(value.i8v);
        if (type == "u16")
            return std::to_string(value.u16v);
        if (type == "i16")
            return std::to_string(value.i16v);
        if (type == "u32")
            return std::to_string(value.u32v);
        if (type == "i32")
            return std::to_string(value.i32v);
        if (type == "f32")
        {
            char buffer[32];
            std::snprintf(buffer, sizeof(buffer), "%.7g", (double)value.f32v);
            return std::string(buffer);
        }
        return std::string(value.str);
    }
}  // namespace mab
