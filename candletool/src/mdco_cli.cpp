#include "mdco_cli.hpp"
#include <fcntl.h>
#include <array>
#include <chrono>
#include <cstddef>
#include <exception>
#include <charconv>
#include <filesystem>
#include <iomanip>
#include <limits>
#include <memory>
#include <ranges>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
#include <csignal>

#include "CLI/CLI.hpp"
#include "MDCO.hpp"
#include "candle.hpp"
#include "candle_types.hpp"
#include "edsEntry.hpp"
#include "edsParser.hpp"
#include "mab_types.hpp"
#include "cfg_map.hpp"
#include "MDObjects.hpp"
#include "md_cli.hpp"
#include "md_update.hpp"
#include "mini/ini.h"

using namespace mab;
bool testRunning = true;

namespace
{
    /// @brief Build an entry for an object not listed in the .eds, so it can be read by address
    /// @param index object index
    /// @param subIndex object subindex, if any
    /// @param typeName CANopen name of the data type, as used in the .eds
    /// @return entry of the given type, nullptr when the type is unknown
    std::unique_ptr<EDSEntry> makeUnlistedEntry(u16                      index,
                                                const std::optional<u8>& subIndex,
                                                const std::string&       typeName)
    {
        struct
        {
            const char*          name;
            EDSEntry::DataType_E type;
        } const types[] = {{"BOOLEAN", EDSEntry::DataType_E::BOOLEAN},
                           {"INTEGER8", EDSEntry::DataType_E::INTEGER8},
                           {"INTEGER16", EDSEntry::DataType_E::INTEGER16},
                           {"INTEGER32", EDSEntry::DataType_E::INTEGER32},
                           {"INTEGER64", EDSEntry::DataType_E::INTEGER64},
                           {"UNSIGNED8", EDSEntry::DataType_E::UNSIGNED8},
                           {"UNSIGNED16", EDSEntry::DataType_E::UNSIGNED16},
                           {"UNSIGNED32", EDSEntry::DataType_E::UNSIGNED32},
                           {"UNSIGNED64", EDSEntry::DataType_E::UNSIGNED64},
                           {"REAL32", EDSEntry::DataType_E::REAL32},
                           {"VISIBLE_STRING", EDSEntry::DataType_E::VISIBLE_STRING},
                           {"OCTET_STRING", EDSEntry::DataType_E::OCTET_STRING}};

        for (const auto& type : types)
        {
            if (typeName != type.name)
                continue;
            // The default value only satisfies the constructor, the value is read from the drive
            return std::make_unique<EDSEntry>(EDSEntry::EDSEntryMetaData{
                .address         = {index, subIndex},
                .parameterName   = md_objects::addressToString(index, subIndex),
                .objectType      = EDSEntry::ObjectType_E::VALUE,
                .storageLocation = EDSEntry::StorageLocation_E::RAM,
                .edsValueMeta =
                    EDSEntry::EDSValueMetaData{.dataType   = type.type,
                                               .accessType = EDSEntry::AccessRights_E::READ_ONLY,
                                               .PDOMapping = false,
                                               .defaultValueStr = "0"},
                .edsContainerMeta = std::nullopt});
        }
        return nullptr;
    }

    /// @brief CANopen object indices are written in hex, so an argument without the 0x prefix
    /// is usually a forgotten prefix rather than a decimal index - point the user at the hex
    /// reading of what was passed, as long as that one exists in the .eds
    /// @param od object dictionary parsed from the .eds file
    /// @param indexOption cli option the index was parsed from, holds the raw argument
    /// @param parsedIndex index as it was parsed by the cli
    /// @param log logger used to report the tip
    void hintHexIndex(EDSObjectDictionary& od,
                      const CLI::Option*   indexOption,
                      u16                  parsedIndex,
                      const Logger&        log)
    {
        if (indexOption == nullptr || indexOption->results().empty())
            return;

        const std::string& argument = indexOption->results().front();
        if (argument.starts_with("0x") || argument.starts_with("0X"))
            return;

        u32 asHex = 0;
        const auto [ptr, ec] =
            std::from_chars(argument.data(), argument.data() + argument.size(), asHex, 16);

        if (ec != std::errc{} || ptr != argument.data() + argument.size())
            return;
        if (asHex > std::numeric_limits<u16>::max() || asHex == parsedIndex)
            return;
        if (!od.hasEntry(static_cast<u16>(asHex)))
            return;

        log.info("Did you mean to access index 0x%04X (%s)? ",
                 asHex,
                 od[static_cast<u16>(asHex)].getEntryMetaData().parameterName.c_str());
    }

    /// @brief Verify that an address exists in the loaded .eds before it gets accessed
    /// @param od object dictionary parsed from the .eds file
    /// @param index object index requested by the user
    /// @param subIndex subindex requested by the user, if any
    /// @param log logger used to report the mismatch
    /// @return true when the address can be accessed
    bool checkAddressInEds(EDSObjectDictionary&     od,
                           u16                      index,
                           const std::optional<u8>& subIndex,
                           const Logger&            log)
    {
        if (!od.hasEntry(index))
        {
            log.error(
                "Object %u (0x%04X) is not present in the loaded .eds file. Either the index is "
                "wrong or the .eds does not match the firmware of the drive - check the eds path "
                "in candletool.ini",
                index,
                index);
            return false;
        }

        EDSEntry&         entry      = od[index];
        const std::string entryName  = entry.getEntryMetaData().parameterName;
        const auto        subIndices = entry.subEntryIndices();

        if (!subIndex.has_value())
        {
            if (!subIndices.empty())
            {
                std::stringstream ss;
                for (const u8 available : subIndices)
                    ss << "0x" << std::hex << std::setw(2) << std::setfill('0')
                       << (unsigned)available << " ";
                log.error(
                    "Object %u (0x%04X) '%s' is a record, it has to be accessed with "
                    "--subindex. Subindices defined in the .eds: %s",
                    index,
                    index,
                    entryName.c_str(),
                    ss.str().c_str());
                return false;
            }
            return true;
        }

        if (subIndices.empty())
        {
            log.error(
                "Object %u (0x%04X) '%s' is a single value, it has no subindices - drop "
                "the --subindex option",
                index,
                index,
                entryName.c_str());
            return false;
        }

        if (!entry.hasSubEntry(subIndex.value()))
        {
            std::stringstream ss;
            for (const u8 available : subIndices)
                ss << "0x" << std::hex << std::setw(2) << std::setfill('0') << (unsigned)available
                   << " ";
            log.error(
                "Subindex %u (0x%02X) is not present in object %u (0x%04X) '%s'. Either the "
                "subindex is wrong or the .eds does not match the firmware of the drive. "
                "Subindices defined in the .eds: %s",
                subIndex.value(),
                subIndex.value(),
                index,
                index,
                entryName.c_str(),
                ss.str().c_str());
            return false;
        }

        return true;
    }
}  // namespace

std::unique_ptr<MDCO, std::function<void(MDCO*)>> MdcoCli::getMdco(
    const std::shared_ptr<canId_t>       mdCanId,
    std::shared_ptr<EDSObjectDictionary> od,
    bool                                 allowLegacy)
{
    m_candleBuilder->useCAN20Frames = true;
    auto candle                     = m_candleBuilder->build().value_or(nullptr);
    if (candle == nullptr)
    {
        return (nullptr);
    }
    candle->init();
    std::function<void(MDCO*)> deleter = [candle](MDCO* ptr)
    {
        delete ptr;
        detachCandle(candle);
    };
    auto md =
        std::unique_ptr<MDCO, std::function<void(MDCO*)>>(new MDCO(*mdCanId, candle, od), deleter);
    if (md->init() == MDCO::Error_t::OK)
    {
        // Drives older than 3.0.0 are only reachable through the update and reset commands
        if (!useEdsMatchingFirmware(*md, od, m_edsPaths, m_log, allowLegacy))
            return nullptr;
        return md;
    }
    else
    {
        m_log.error("Could not connect to MD!");
        return nullptr;
    }
}

MdcoCli::MdcoCli(CLI::App& rootCli, CANdleToolCtx_S ctx) : m_rootCli(rootCli), m_ctx(ctx)
{
    m_log.m_tag     = "MDCO_CLI";
    m_log.m_layer   = Logger::ProgramLayer_E::TOP;
    m_candleBuilder = m_ctx.candleBranchVec.at(0).candleBuilder;

    std::filesystem::path configFilePath =
        m_ctx.packageEtcPath->string() + "/config/candletool.ini";

    auto loadEDS =
        [this,
         configFilePath]() -> std::pair<std::shared_ptr<EDSObjectDictionary>, EDSParser::Error_t>
    {
        auto edsPaths = readEdsPaths(configFilePath, m_log);
        if (!edsPaths.has_value())
        {
            exit(1);
        }
        m_edsPaths = edsPaths.value();

        // Which dictionary a command ran against decides how its arguments were interpreted, so
        // name it before the command is carried out - visible from -v2 up
        m_log.debug("Describing the drive with %s", edsPaths.value().current.c_str());

        auto odPair = EDSParser::load(edsPaths.value().current);
        if (odPair.second != EDSParser::Error_t::OK)
        {
            m_log.warn("EDS parsing failed!");
        }
        return odPair;
    };

    CLI::App* mdco = m_rootCli.add_subcommand("mdco", "Send CANopen command instead of CAN FD.");
    const std::shared_ptr<canId_t> mdCanId = std::make_shared<canId_t>(10);
    auto*                          mdCanIdOption =
        mdco->add_option("-i,--id", *mdCanId, "CAN ID of the MD to interact with.");

    // BLINK ============================================================================

    CLI::App* blink =
        mdco->add_subcommand("blink", "Blink LEDs on MD drive.")->needs(mdCanIdOption);
    blink->callback(
        [this, mdCanId, loadEDS]()
        {
            auto od   = loadEDS().first;
            auto mdco = getMdco(mdCanId, od);
            if (mdco == nullptr)
                return m_log.error("Failed to conect to mdco!");
            if (mdco->blink() != MDCO::Error_t::OK)
            {
                m_log.error("Failed to blink MD device with ID %d", *mdCanId);
                return;
            }
            m_log.success("Blinking MD device with ID %d", *mdCanId);
        });

    // CAN ============================================================================

    CLI::App*  can = mdco->add_subcommand("can", "Configure CAN id of the driver.")
                         ->needs(mdCanIdOption)
                         ->require_option();
    CanOptions canOptions(can);
    can->callback(
        [this, mdCanId, canOptions, loadEDS]()
        {
            auto od   = loadEDS().first;
            auto mdco = getMdco(mdCanId, od);
            if (mdco == nullptr)
                return;

            constexpr canId_t minId = 10, maxId = 127;
            if (*canOptions.canId < minId || *canOptions.canId > maxId)
            {
                m_log.error(
                    "CAN id out of range! Valid range is %u-%u", (unsigned)minId, (unsigned)maxId);
                return;
            }
            if (*canOptions.canId == *mdCanId)
            {
                m_log.warn("Drive already has CAN id %u, nothing to change", (unsigned)*mdCanId);
                return;
            }

            // set new can id, its data type differs between .eds revisions
            EDSEntry* canIdObj = md_objects::resolveObject(*od, md_objects::CAN_ID, m_log);
            if (canIdObj == nullptr)
                return;
            if (canIdObj->setFromString(std::to_string(*canOptions.canId)) !=
                    EDSEntry::Error_t::OK ||
                mdco->writeSDO(*canIdObj) != MDCO::Error_t::OK)
            {
                m_log.error("Failed setting id of %u", (unsigned)*canOptions.canId);
                return;
            }

            // activate the new id, it is applied on NMT reset communication. The drive may
            // already answer from the new id, so a failed transfer here is not conclusive, the
            // validation below is
            mdco->resetCommunicationNMT();
            mdco = nullptr;
            std::this_thread::sleep_for(std::chrono::milliseconds(500));

            // validate by reading the id back from the new address
            auto newCanId = std::make_shared<canId_t>(*canOptions.canId);
            mdco          = getMdco(newCanId, od);
            if (mdco == nullptr)
            {
                m_log.error("Drive does not respond on new CAN id %u", (unsigned)*newCanId);
                return;
            }
            canIdObj = md_objects::resolveObject(*od, md_objects::CAN_ID, m_log);
            if (canIdObj == nullptr || mdco->readSDO(*canIdObj) != MDCO::Error_t::OK ||
                std::strtoul(canIdObj->getAsString().c_str(), nullptr, 0) != *newCanId)
            {
                m_log.error("Could not validate new CAN id %u", (unsigned)*newCanId);
                return;
            }

            if (*canOptions.save && mdco->save() != MDCO::Error_t::OK)
            {
                m_log.error("Failed to save parameters!");
                return;
            }

            m_log.success("CAN id changed from %u to %u%s",
                          (unsigned)*mdCanId,
                          (unsigned)*newCanId,
                          *canOptions.save ? " and saved" : ", use --save to make it persistent");
        });

    // CONFIG ===========================================================================
    auto* config = mdco->add_subcommand("config", "Manage configuration of the driver.")
                       ->needs(mdCanIdOption)
                       ->require_subcommand();
    // Download configuration file
    auto* downloadConfig =
        config->add_subcommand("download", "Download configuration from MD drive.");

    ConfigOptions downloadConfigOptions(downloadConfig);

    downloadConfig->callback(
        [this, loadEDS, mdCanId, downloadConfigOptions]()
        {
            auto od = loadEDS().first;
            auto md = getMdco(mdCanId, od);
            if (md == nullptr)
            {
                return;
            }

            std::filesystem::path configFilePath = *downloadConfigOptions.configFile;
            if (configFilePath.empty())
            {
                m_log.error("Configuration file path is empty!");
                return;
            }

            CfgValues_S cfg;
            if (!cfgDownloadMdco(*md, *od, cfg) || !cfgSave(configFilePath, cfg))
                return;
            m_log.success("Configuration downloaded successfully to %s",
                          configFilePath.string().c_str());
        });

    // Upload configuration file
    auto* uploadConfig =
        config->add_subcommand("upload", "Upload configuration to MD drive.")->needs(mdCanIdOption);

    ConfigOptions uploadConfigOptions(uploadConfig);

    uploadConfig->callback(
        [this, loadEDS, mdCanId, uploadConfigOptions]()
        {
            auto od = loadEDS().first;
            auto md = getMdco(mdCanId, od);
            if (md == nullptr)
            {
                return;
            }

            std::filesystem::path configFilePath = *uploadConfigOptions.configFile;
            if (configFilePath.empty())
            {
                m_log.error("Configuration file path is empty!");
                return;
            }
            // Same as md: absolute, relative to cwd with `./`, otherwise relative to the motors
            // config directory
            if (!configFilePath.is_absolute() && !configFilePath.string().starts_with("./") &&
                !configFilePath.string().starts_with("../"))
                configFilePath = getMotorsConfigPath() / configFilePath;

            CfgValues_S cfg;
            if (!cfgLoad(configFilePath, cfg))
                return;
            if (!cfgUploadMdco(*md, *od, cfg))
            {
                m_log.error("Configuration not saved, fix the errors above and upload again");
                return;
            }

            if (md->save() != MDCO::Error_t::OK)
            {
                m_log.error("Could not save configuration!");
                return;
            }
            m_log.success("Uploaded configuration to the MD!");
        });
    // CLEAR ============================================================================

    CLI::App* clear =
        mdco->add_subcommand("clear", "Clear MD drive errors and warnings.")->needs(mdCanIdOption);
    clear->callback(
        [this, mdCanId, loadEDS]()
        {
            auto od   = loadEDS().first;
            auto mdco = getMdco(mdCanId, od);
            if (mdco == nullptr)
                return m_log.error("Failed to conect to mdco!");
            if (mdco->clearErrors() != MDCO::Error_t::OK)
            {
                m_log.error("Failed to clear errors!");
            }
            m_log.success("Cleared errors and warnings");
        });

    // DISCOVER ============================================================================
    CLI::App* discover = mdco->add_subcommand("discover",
                                              "Discover MD drives on the"
                                              " network.")
                             ->excludes(mdCanIdOption);

    discover->callback(
        [this, loadEDS]()
        {
            auto candle = std::unique_ptr<Candle>(
                attachCandle(*(m_candleBuilder->datarate), *(m_candleBuilder->busType), true));
            std::vector<canId_t> mdIds;
            auto                 od = loadEDS().first;
            mdIds                   = MDCO::discoverOpenMDs(candle.get(), od);
            m_log.info("Discovered MDCOs: ");
            for (const auto& id : mdIds)
            {
                m_log.info("- %d", id);
            }
        });

    // EDS ============================================================================
    CLI::App* eds = mdco->add_subcommand("eds",
                                         "Select the .eds object dictionary the drive is "
                                         "described with.")
                        ->excludes(mdCanIdOption);

    const auto edsSelection = std::make_shared<std::string>();
    eds->add_option("selection",
                    *edsSelection,
                    "Version of one of the .eds files that come with candletool (e.g. 1.2) or a "
                    "path to any .eds file. Without it the current selection is printed.");

    eds->callback(
        [this, configFilePath, edsSelection]()
        {
            if (edsSelection->empty())
            {
                reportEdsSelection(configFilePath, m_log);
                return;
            }
            // The selection is kept in candletool.ini, so the following runs use it as well
            selectEds(*edsSelection, configFilePath, m_log);
        });

    // ENCODER CANopen ============================================================================
    CLI::App* encoder = mdco->add_subcommand("encoder", "Encoder test");

    // ENCODER display
    CLI::App* encoderDisplay = encoder->add_subcommand("display", "Display MD motor position.");
    encoderDisplay->callback(
        [this, mdCanId, loadEDS]()
        {
            auto od   = loadEDS().first;
            auto mdco = getMdco(mdCanId, od);
            if (mdco == nullptr)
                return m_log.error("Failed to conect to mdco!");
            MDCO::Error_t err = mdco->readSDO(((*od)[0x6064]));
            if (err != MDCO::Error_t::OK)
            {
                m_log.error("Error reading encoder value");
            }
            m_log.success("The value of the encoder is: %i",
                          (i32)(canopen_types::INTEGER32_t)((*od)[0x6064]));
        });

    // SDO ============================================================================

    CLI::App* sdo =
        mdco->add_subcommand("sdo", "Access MD drive via OD SDO read/write.")->needs(mdCanIdOption);

    // REGISTER read
    CLI::App* sdoRead = sdo->add_subcommand("read", "Read MD register.");

    ReadOptions readOption(sdoRead);

    sdoRead->callback(
        [this, mdCanId, readOption, loadEDS]()
        {
            auto od = loadEDS().first;
            if (!readOption.type->empty())
            {
                auto entry =
                    makeUnlistedEntry(*readOption.index, *readOption.subindex, *readOption.type);
                if (entry == nullptr)
                {
                    m_log.error("Unknown data type %s!", readOption.type->c_str());
                    return;
                }
                auto mdco = getMdco(mdCanId, od);
                if (mdco == nullptr)
                    return m_log.error("Failed to conect to mdco!");
                if (mdco->readSDO(*entry) != MDCO::Error_t::OK)
                {
                    m_log.error("could not read this sdo!");
                    return;
                }
                m_log.success("%s = %s",
                              entry->getEntryMetaData().parameterName.c_str(),
                              entry->getAsString().c_str());
                return;
            }
            if (!checkAddressInEds(*od, *readOption.index, *readOption.subindex, m_log))
            {
                hintHexIndex(*od, readOption.optionsMap.at("index"), *readOption.index, m_log);
                return;
            }

            auto mdco = getMdco(mdCanId, od);
            if (mdco == nullptr)
                return m_log.error("Failed to conect to mdco!");

            if (readOption.subindex->has_value())
            {
                if (!(*od)[*readOption.index][readOption.subindex->value()]
                         .getValueMetaData()
                         .has_value())
                {
                    m_log.error("This sdo has no value to read!");
                    return;
                }
                auto err = mdco->readSDO((*od)[*readOption.index][readOption.subindex->value()]);
                if (err != MDCO::Error_t::OK)
                {
                    m_log.error("could not read this sdo!");
                    hintHexIndex(*od, readOption.optionsMap.at("index"), *readOption.index, m_log);
                    return;
                }
                m_log.success(
                    "%s = %s",
                    (*od)[*readOption.index][readOption.subindex->value()]
                        .getEntryMetaData()
                        .parameterName.c_str(),
                    (*od)[*readOption.index][readOption.subindex->value()].getAsString().c_str());
            }
            else
            {
                if (!(*od)[*readOption.index].getValueMetaData().has_value())
                {
                    m_log.error("This sdo has no value to read!");
                    return;
                }
                auto err = mdco->readSDO((*od)[*readOption.index]);
                if (err != MDCO::Error_t::OK)
                {
                    m_log.error("could not read this sdo!");
                    hintHexIndex(*od, readOption.optionsMap.at("index"), *readOption.index, m_log);
                    return;
                }
                m_log.success("%s = %s",
                              (*od)[*readOption.index].getEntryMetaData().parameterName.c_str(),
                              (*od)[*readOption.index].getAsString().c_str());
            }
        });

    // REGISTER write
    CLI::App*    sdoWrite = sdo->add_subcommand("write", "Write MD register.");
    std::string  sdoValueString;
    WriteOptions writeOption(sdoWrite);

    sdoWrite->callback(
        [this, mdCanId, writeOption, loadEDS]()
        {
            auto od = loadEDS().first;
            if (!checkAddressInEds(*od, *writeOption.index, *writeOption.subindex, m_log))
            {
                hintHexIndex(*od, writeOption.optionsMap.at("index"), *writeOption.index, m_log);
                return;
            }

            auto mdco = getMdco(mdCanId, od);
            if (mdco == nullptr)
                return m_log.error("Failed to conect to mdco!");

            if (writeOption.subindex->has_value())
            {
                if (!(*od)[*writeOption.index][writeOption.subindex->value()]
                         .getValueMetaData()
                         .has_value())
                {
                    m_log.error("This sdo has no value to write!");
                    return;
                }
                (*od)[*writeOption.index][writeOption.subindex->value()].setFromString(
                    *writeOption.valueStr);
                auto err = mdco->writeSDO((*od)[*writeOption.index][writeOption.subindex->value()]);
                if (err != MDCO::Error_t::OK)
                {
                    m_log.error("could not write this sdo!");
                    hintHexIndex(
                        *od, writeOption.optionsMap.at("index"), *writeOption.index, m_log);
                    return;
                }
                m_log.success(
                    "%s = %s",
                    (*od)[*writeOption.index][writeOption.subindex->value()]
                        .getEntryMetaData()
                        .parameterName.c_str(),
                    (*od)[*writeOption.index][writeOption.subindex->value()].getAsString().c_str());
            }
            else
            {
                if (!(*od)[*writeOption.index].getValueMetaData().has_value())
                {
                    m_log.error("This sdo has no value to write!");
                    return;
                }
                (*od)[*writeOption.index].setFromString(*writeOption.valueStr);
                auto err = mdco->writeSDO((*od)[*writeOption.index]);
                if (err != MDCO::Error_t::OK)
                {
                    m_log.error("could not write this sdo!");
                    hintHexIndex(
                        *od, writeOption.optionsMap.at("index"), *writeOption.index, m_log);
                    return;
                }
                m_log.success("%s = %s",
                              (*od)[*writeOption.index].getEntryMetaData().parameterName.c_str(),
                              (*od)[*writeOption.index].getAsString().c_str());
            }
        });

    // RESET ============================================================================
    CLI::App* reset = mdco->add_subcommand("reset", "Reset MD drive.")->needs(mdCanIdOption);
    reset->callback(
        [this, mdCanId, loadEDS]()
        {
            // the reset command lives at 0x2003:02 in md_1.1 and at 0x2023:08 in md_1.2, the
            // dictionary matching the drive firmware is picked so both are reachable
            auto od = loadEDS().first;
            auto md = getMdco(mdCanId, od, true);
            if (md == nullptr)
                return m_log.error("Failed to conect to mdco!");
            MDCO::Error_t err = md->reset();
            if (err != MDCO::Error_t::OK)
            {
                m_log.error("Error resetting MD device with ID %d", *mdCanId);
                return;
            }
            m_log.success("Driver %d is restarting", (unsigned int)*mdCanId);
        });

    // UPDATE ===========================================================================
    CLI::App* update =
        mdco->add_subcommand("update", "Update firmware on MD drive.")->needs(mdCanIdOption);
    UpdateOptions updateOptions(update, "mdco");
    update->callback(
        [this, mdCanId, updateOptions]()
        {
            const UpdateOptions& o     = updateOptions;
            mdUpdate::Drive_E    drive = mdUpdate::Drive_E::MDCO;
            if (*o.recovery)
                drive = mdUpdate::Drive_E::BOOTLOADER;
            else if (*o.legacyMigration)
                drive = mdUpdate::Drive_E::MDCO_LEGACY;
            const mdUpdate::Target target = {
                *mdCanId, drive, m_candleBuilder, *m_ctx.packageEtcPath};

            if (!o.readStorage->empty())
            {
                mdUpdate::readStorage(target, *o.readStorage);
                return;
            }

            if (*o.forceErase)
            {
                m_log.info(
                    "The force-erase will erase the whole configuration from the drive, "
                    "including bootloader configuration. Drives' CAN ID will be set default 100 "
                    "(0x64)! Proceed?");
                if (!userConfirm())
                    return m_log.error("Factory Reset aborted by user!");
                mdUpdate::eraseConfig(target);
                return;
            }

            std::filesystem::path file = *o.pathToMabFile;
            if (!file.empty())
                m_log.info("Overriding download of file. Using local provided path.");
            else
            {
                version_ut version = {.i = 0};
                const bool latest  = *o.fwVersion == "latest";
                if (!latest && !mdUpdate::parseVersion(*o.fwVersion, &version))
                    return m_log.error(
                        "Please provide version of fw (X.Y.Z) or \"latest\" keyword in the "
                        "argument! For example candletool mdco update latest");
                if (!latest && version.s.major < 3)
                {
                    if (*o.legacyMigration)
                        return m_log.error(
                            "Legacy migration only installs firmware 3.0.0 or newer!");
                    if (*o.otherVariant)
                        return m_log.error(
                            "Switching between MD and MDCO firmware requires firmware >= 3.0.0! "
                            "Refer to https://mabrobotics.github.io/MD80-x-CANdle-Documentation "
                            "Downloads section, for manual procedure of migration between MD "
                            "Protocol and CANOpen.");
                    mdUpdate::flashLegacy(target, *o.fwVersion);
                    return;
                }
                auto downloaded =
                    mdUpdate::download(*o.fwVersion,
                                       *o.otherVariant ? MabFileParser::Variant_E::MD
                                                       : MabFileParser::Variant_E::MDCO);
                if (!downloaded)
                    return;
                file = *downloaded;
            }
            mdUpdate::flash(target, file);
        });

    // Calibration
    CLI::App* setupCalib = mdco->add_subcommand("calibration", "Calibrate main MD encoder.");

    CalibrationOptions calibrationOptions(setupCalib);
    setupCalib->callback(
        [this, mdCanId, loadEDS, calibrationOptions]()
        {
            std::string calibrationName =
                *calibrationOptions.calibrationOfEncoder == std::string_view("main")
                    ? "Run Calibration"
                    : "Run Output Encoder Calibration";
            m_log.debug("Running cal with: %s", calibrationName.c_str());
            auto od   = loadEDS().first;
            auto mdco = getMdco(mdCanId, od);
            if (mdco == nullptr)
                return m_log.error("Failed to conect to mdco!");
            if (mdco->enterConfigMode() != MDCO::Error_t::OK)
            {
                m_log.error("Could not enter config mode!");
                return;
            }

            // Resistance and inductance are measured by the main encoder calibration, the aux
            // one uses them, so they are cleared only when the main one runs
            if (*calibrationOptions.autodetect)
            {
                if (*calibrationOptions.calibrationOfEncoder != std::string_view("main"))
                {
                    m_log.error("--autodetect needs the main encoder calibration");
                    return;
                }
                for (const char* name : {"Phase Resistance", "Phase Inductance"})
                {
                    auto obj = od->getEntryByName(name);
                    if (!obj.has_value())
                    {
                        m_log.error("Could not find %s in the .eds file!", name);
                        return;
                    }
                    obj.value().get() = (canopen_types::REAL32_t)0.f;
                    if (mdco->writeSDO(obj.value().get()) != MDCO::Error_t::OK)
                    {
                        m_log.error("Could not clear %s!", name);
                        return;
                    }
                }
                m_log.info("Motor resistance and inductance cleared");
            }

            auto calibrationOpt = od->getEntryByName(calibrationName);
            if (!calibrationOpt.has_value())
            {
                m_log.error("Could not find %s command in the .eds file!", calibrationName.data());
                return;
            }

            auto& calibrationObj = calibrationOpt.value().get();
            calibrationObj       = (canopen_types::BOOLEAN_t)1;
            if (mdco->writeSDO(calibrationObj) != MDCO::Error_t::OK)
            {
                m_log.error("Could not write SDO calibration command!");
                return;
            }
            m_log.info("Calibration is running...");

            // Wait up to calibrationTime, finish early once the "routine in progress" flag has
            // been seen and then cleared (firmware without the flag -> full wait)
            constexpr f32 calibrationTime = 25;  // seconds
            constexpr u32 ROUTINE_BIT = 1u << (u32)MDStatus::MiscStatusBits::WarnRoutineInProgress;
            EDSEntry* miscStatus  = md_objects::resolveObject(*od, md_objects::MISC_STATUS, m_log);
            bool      seenRunning = false;
            f32       dt          = 0.25;
            // drive resets after calibration, failed reads are expected -> mute them
            mdco->setLogLevel(Logger::LogLevel_E::SILENT);
            for (f32 t = 0.; t < calibrationTime; t += dt)
            {
                m_log.progress(t / calibrationTime);
                usleep(dt * 1'000'000);
                if (miscStatus == nullptr || mdco->readSDO(*miscStatus) != MDCO::Error_t::OK)
                    continue;
                bool running = (canopen_types::UNSIGNED32_t)*miscStatus & ROUTINE_BIT;
                if (running)
                    seenRunning = true;
                else if (seenRunning)
                    break;
            }
            mdco->setLogLevel(std::nullopt);
            m_log.progress(1.0f);

            auto encoderStatus =
                *calibrationOptions.calibrationOfEncoder == std::string_view("main")
                    ? mdco->getMainEncoderStatus()
                    : mdco->getOutputEncoderStatus();
            if (encoderStatus.second != MDCO::Error_t::OK)
                return m_log.error("Could not get calibration status from MD!");
            if (encoderStatus.first.at(MDStatus::EncoderStatusBits::ErrorCalibration).isSet())
                return m_log.error("Calibration failed!");
            m_log.success("Calibration completed!");
        });

    // SETUP info
    CLI::App* info = mdco->add_subcommand("info", "Display info about the MD drive.");
    info->callback(
        [this, mdCanId, loadEDS]()
        {
            auto od   = loadEDS().first;
            auto mdco = getMdco(mdCanId, od);
            if (mdco == nullptr)
            {
                m_log.error("Failed to conect to mdco!");
                return;
            }

            for (auto& object : *od)
            {
                u32 idx = object.first;
                // error fields skipped
                bool skip = false;
                switch (idx)
                {
                    case 0x1003:
                    case 0x1801:
                        skip = true;
                        break;
                    default:
                        skip = false;
                        break;
                }
                if (skip)
                    continue;
                if (object.second.getContainerMetaData().has_value())
                {
                    std::stringstream ss;
                    ss << "[0x" << std::hex << idx << "] "
                       << object.second.getEntryMetaData().parameterName;
                    m_log.info("%s", ss.str().c_str());
                    for (auto& subobject : object.second)
                    {
                        if (mdco->readSDO(*subobject.second) != MDCO::Error_t::OK)
                        {
                            m_log.error("could not read object %s",
                                        subobject.second->getEntryMetaData().parameterName.c_str());
                            continue;
                        }
                        std::stringstream ss;
                        ss << "[0x" << std::hex << idx << "]" << "[0x"
                           << (unsigned int)subobject.second->getEntryMetaData()
                                  .address.second.value()
                           << "]" << subobject.second->getEntryMetaData().parameterName << " = "
                           << subobject.second->getAsString();
                        m_log.info("%s", ss.str().c_str());
                    }
                    continue;
                }
                if (mdco->readSDO(object.second) != MDCO::Error_t::OK)
                {
                    m_log.error("could not read object %s",
                                object.second.getEntryMetaData().parameterName.c_str());
                    continue;
                }
                std::stringstream ss;
                ss << "[0x" << std::hex << idx << "] "
                   << object.second.getEntryMetaData().parameterName << " = "
                   << object.second.getAsString();
                m_log.info("%s", ss.str().c_str());
            }

            // Same summary as md info
            auto readStatus = [&](const md_objects::ObjectRef& ref) -> u32
            {
                EDSEntry* obj = md_objects::resolveObject(*od, ref, m_log);
                if (obj == nullptr)
                    return 0;
                if (mdco->readSDO(*obj) != MDCO::Error_t::OK)
                {
                    m_log.error("could not read %s", ref.label.data());
                    return 0;
                }
                return (u32)std::strtoul(obj->getAsString().c_str(), nullptr, 0);
            };
            m_log << std::endl;
            printStatusSummary(m_log,
                               {.mainEncoder   = readStatus(md_objects::MAIN_ENCODER_STATUS),
                                .auxEncoder    = readStatus(md_objects::AUX_ENCODER_STATUS),
                                .calibration   = readStatus(md_objects::CALIBRATION_STATUS),
                                .bridge        = readStatus(md_objects::BRIDGE_STATUS),
                                .hardware      = readStatus(md_objects::HARDWARE_STATUS),
                                .communication = readStatus(md_objects::COMMUNICATION_STATUS),
                                .motion        = readStatus(md_objects::MOTION_STATUS),
                                .misc          = readStatus(md_objects::MISC_STATUS),
                                .config        = readStatus(md_objects::CONFIG_STATUS),
                                .hasAuxEncoder = readStatus(md_objects::AUX_ENCODER_TYPE) != 0});

            EDSEntry* homingStatus =
                md_objects::resolveObject(*od, md_objects::HOMING_STATUS, m_log);
            if (homingStatus != nullptr && mdco->readSDO(*homingStatus) == MDCO::Error_t::OK)
            {
                u32 raw = (u32)std::strtoul(homingStatus->getAsString().c_str(), nullptr, 0);
                m_log << "- homing status: \t\t0x" << std::hex << raw << std::dec << " ("
                      << homingStatusToString(raw) << ")" << std::endl;
            }
        });

    // Save
    CLI::App* save =
        mdco->add_subcommand("save", "Save registers to persistant memory and reset the driver.");
    save->callback(
        [this, mdCanId, loadEDS]()
        {
            auto od   = loadEDS().first;
            auto mdco = getMdco(mdCanId, od);
            if (mdco == nullptr)
            {
                m_log.error("could not connect to MD via CANopen!");
                return;
            }
            if (mdco->save() != MDCO::Error_t::OK)
            {
                m_log.error("Saving failed!");
                return;
            }
            m_log.success("Saving registers succesful!");
        });

    // candletool mdco homing
    CLI::App* homing =
        mdco->add_subcommand("homing", "Run the homing procedure.")->needs(mdCanIdOption);

    auto homingMethod = std::make_shared<i32>(0);
    auto homingVel    = std::make_shared<f32>(0.f);
    auto homingAcc    = std::make_shared<f32>(0.f);
    auto homingTrq    = std::make_shared<f32>(0.f);
    auto homingTravel = std::make_shared<f32>(0.f);
    auto homingTmo    = std::make_shared<u32>(30);

    CLI::Option* homingMethodOpt = homing->add_option(
        "--method",
        *homingMethod,
        "Homing method (0x6098): -1 hard stop CW, -2 hard stop CCW, -3 torque push CW, "
        "-4 torque push CCW.");
    CLI::Option* homingVelOpt =
        homing->add_option("--velocity", *homingVel, "Search velocity in rad/s (0x6099).");
    CLI::Option* homingAccOpt = homing->add_option(
        "--acceleration", *homingAcc, "Search acceleration in rad/s^2 (0x609A).");
    CLI::Option* homingTrqOpt = homing->add_option(
        "--torque", *homingTrq, "Hard stop torque, normalized to the rated torque (0x2013:01).");
    CLI::Option* homingTravelOpt = homing->add_option(
        "--travel", *homingTravel, "Travel limit of the search in rad (0x2013:02).");
    homing->add_option("--timeout", *homingTmo, "Give up after this many seconds.");

    homing->callback(
        [this,
         mdCanId,
         loadEDS,
         homingMethod,
         homingVel,
         homingAcc,
         homingTrq,
         homingTravel,
         homingTmo,
         homingMethodOpt,
         homingVelOpt,
         homingAccOpt,
         homingTrqOpt,
         homingTravelOpt]()
        {
            auto od   = loadEDS().first;
            auto mdco = getMdco(mdCanId, od);
            if (mdco == nullptr)
                return m_log.error("Failed to conect to mdco!");

            // parameters left out keep the value already stored in the drive
            if (*homingMethodOpt)
            {
                if (*homingMethod > -1 || *homingMethod < -4)
                    return m_log.error("Homing method must be one of -1, -2, -3, -4!");
                if (mdco->setHomingMethod((MDCO::HomingMethod)*homingMethod) != MDCO::Error_t::OK)
                    return m_log.error("Failed to set the homing method!");
            }
            if (*homingVelOpt && mdco->setHomingVelocity(*homingVel) != MDCO::Error_t::OK)
                return m_log.error("Failed to set the homing velocity!");
            if (*homingAccOpt && mdco->setHomingAcceleration(*homingAcc) != MDCO::Error_t::OK)
                return m_log.error("Failed to set the homing acceleration!");
            if (*homingTrqOpt && mdco->setHomingTorque(*homingTrq) != MDCO::Error_t::OK)
                return m_log.error("Failed to set the homing torque!");
            if (*homingTravelOpt && mdco->setHomingMaxTravel(*homingTravel) != MDCO::Error_t::OK)
                return m_log.error("Failed to set the homing travel limit!");

            if (mdco->setOperationMode(mab::ModesOfOperation::Homing) != MDCO::Error_t::OK)
                return m_log.error("Failed to enter homing mode!");
            if (mdco->enable() != MDCO::Error_t::OK)
                return m_log.error("Failed to enable the drive!");

            // the previous result stays in the statusword until the drive picks the start up
            const bool wasIdle = mdco->getHomingState().first == MDCO::HomingState::InProgress;

            if (mdco->startHoming() != MDCO::Error_t::OK)
            {
                mdco->disable();
                return m_log.error("Failed to start homing!");
            }
            m_log.info("Homing started, use Ctrl+C to abort.");

            constexpr u32 POLL_MS  = 50;
            constexpr u32 GRACE_MS = 1'000;

            bool started = wasIdle;
            bool done    = false;
            testRunning  = true;
            std::signal(SIGINT, [](int) { testRunning = false; });
            for (u32 elapsedMs = 0; testRunning; elapsedMs += POLL_MS)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(POLL_MS));
                auto state = mdco->getHomingState().first;

                if (!started)
                {
                    if (state == MDCO::HomingState::InProgress)
                        started = true;
                    else if (elapsedMs > GRACE_MS)
                    {
                        m_log.error("The drive did not take the homing command!");
                        break;
                    }
                    continue;
                }
                if (state == MDCO::HomingState::Attained)
                {
                    m_log.success("Homing completed, position zeroed.");
                    done = true;
                    break;
                }
                if (state == MDCO::HomingState::Error)
                {
                    m_log.error(
                        "Homing failed - the hard stop was not reached within the travel limit, "
                        "or the parameters are invalid.");
                    break;
                }
                if (elapsedMs > *homingTmo * 1'000)
                {
                    m_log.error("Homing did not finish within %u s!", *homingTmo);
                    break;
                }
            }
            if (!testRunning && !done)
            {
                mdco->abortHoming();
                m_log.info("Homing aborted!");
            }

            if (mdco->disable() != MDCO::Error_t::OK)
                m_log.error("Failed disable");
        });

    // candletool mdco test
    CLI::App* test = mdco->add_subcommand("test", "Test the MD drive movement.")
                         ->needs(mdCanIdOption)
                         ->require_subcommand();

    // candletool mdco test move
    CLI::App* testMove =
        test->add_subcommand("move", "Validate if motor can move.")->require_subcommand();

    // candletool mdco test move absolute
    CLI::App* testMoveAbs = testMove->add_subcommand(
        "absolute", "Move motor to absolute position using position profile mode.");

    MoveOptions moveOptionsAbs(testMoveAbs, "rad");

    testMoveAbs->callback(
        [this, mdCanId, loadEDS, moveOptionsAbs]()
        {
            auto od   = loadEDS().first;
            auto mdco = getMdco(mdCanId, od);
            if (mdco == nullptr)
                return m_log.error("Failed to conect to mdco!");
            if (mdco->setOperationMode(mab::ModesOfOperation::ProfilePosition) != MDCO::Error_t::OK)
                return m_log.error("Failed move");

            // cruise speed of the profile
            if (mdco->setProfileVelocity(10.0f) != MDCO::Error_t::OK)
                return m_log.error("Failed move");

            if (mdco->setTargetPosition(*moveOptionsAbs.target) != MDCO::Error_t::OK)
                return m_log.error("Failed move");

            if (mdco->enable() != MDCO::Error_t::OK)
                return m_log.error("Failed move");

            std::signal(SIGINT, [](int) { testRunning = false; });
            while (!mdco->targetReached().first && testRunning)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                auto position = mdco->getPosition().first;
                std::cout << "Pos: " << position << "\t\r" << std::flush;
                mdco->setTargetPosition(
                    *moveOptionsAbs.target);  // get driver unstuck from quickstop
            }
            if (!testRunning)
                m_log.info("Test move disabled!");
            else
                m_log.success("Target Reached!");

            if (mdco->disable() != MDCO::Error_t::OK)
            {
                m_log.error("Failed disable");
                return;
            }
        });

    // candletool mdco test move relative
    CLI::App* testMoveRel = testMove->add_subcommand(
        "relative", "Move motor to relative position using impedance mode.");

    MoveOptions moveOptionsRel(testMoveRel, "rad");

    testMoveRel->callback(
        [this, mdCanId, loadEDS, moveOptionsRel]()
        {
            auto od   = loadEDS().first;
            auto mdco = getMdco(mdCanId, od);
            if (mdco == nullptr)
                return m_log.error("Failed to conect to mdco!");
            if (mdco->disable() != MDCO::Error_t::OK)
            {
                m_log.error("Failed move");
                return;
            }
            if (mdco->setOperationMode(mab::ModesOfOperation::Impedance) != MDCO::Error_t::OK)
            {
                m_log.error("Failed move");
                return;
            }

            // Arbitrary clamping, better to change that in the future
            *moveOptionsRel.target = std::clamp(*moveOptionsRel.target, -2.0f, 2.0f);

            float target = mdco->getPosition().first;
            float step   = *moveOptionsRel.target / 100;
            mdco->setTargetPosition(target);

            if (mdco->enable() != MDCO::Error_t::OK)
            {
                m_log.error("Failed move");
                return;
            }

            for (i32 i = 0; i < 100; i++)
            {
                target += step;
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                m_log << "Pos: " << mdco->getPosition().first << '\n';
                m_log << "Target: " << target << '\n';
                mdco->setTargetPosition(target);
            }

            m_log.success("Target Reached!");

            if (mdco->disable() != MDCO::Error_t::OK)
            {
                m_log.error("Failed disable");
                return;
            }
        });
    // candletool mdco test move velocity
    CLI::App* testMoveVel =
        testMove->add_subcommand("velocity", "Move motor with specified velocity.");

    MoveOptions moveOptionsVel(testMoveVel, "rad/s");

    testMoveVel->callback(
        [this, mdCanId, loadEDS, moveOptionsVel]()
        {
            auto od   = loadEDS().first;
            auto mdco = getMdco(mdCanId, od);
            if (mdco == nullptr)
                return m_log.error("Failed to conect to mdco!");
            if (mdco->disable() != MDCO::Error_t::OK)
            {
                m_log.error("Failed move");
                return;
            }
            if (mdco->setOperationMode(mab::ModesOfOperation::ProfileVelocity) != MDCO::Error_t::OK)
            {
                m_log.error("Failed move");
                return;
            }
            m_log.info("Loop starting, use Ctrl+C to stop.");
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            if (mdco->enable() != MDCO::Error_t::OK)
            {
                m_log.error("Failed move");
                return;
            }
            if (mdco->setOperationMode(mab::ModesOfOperation::ProfileVelocity) != MDCO::Error_t::OK)
            {
                m_log.error("Failed move");
                return;
            }
            auto targetVelocity = *moveOptionsVel.target;
            auto velocity       = mdco->getVelocity().first;
            std::signal(SIGINT, [](int) { testRunning = false; });
            while (testRunning)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                velocity = mdco->getVelocity().first;
                m_log << "Vel: " << velocity << '\n';
                m_log << "Target: " << targetVelocity << '\n';
                mdco->setTargetVelocity(targetVelocity);
            }

            m_log.success("Test move stopped!");

            if (mdco->disable() != MDCO::Error_t::OK)
            {
                m_log.error("Failed disable");
                return;
            }
        });
}
