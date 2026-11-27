#include "config.h"

#include "vpd_tool.hpp"

#include "tool_constants.hpp"
#include "tool_error_codes.hpp"
#include "tool_table.hpp"
#include "tool_types.hpp"
#include "tool_utils.hpp"

#include <cstdlib>
#include <iostream>
#include <print>
#include <regex>
#include <tuple>
namespace vpd
{
// {Record, Keyword} -> {attribute name, number of bits in keyword, starting bit
// position, enabled value, disabled value}
// Note: we do not care about min/max value for the BIOS attribute here.
const types::BiosAttributeKeywordMap VpdTool::m_biosAttributeVpdKeywordMap = {
    {{"VSYS", "MM"},
     {{"hb_memory_mirror_mode", constants::VALUE_8, std::nullopt,
       constants::VALUE_2, constants::VALUE_1}}},
    {{"VSYS", "BA"},
     {{"pvm_keep_and_clear", constants::VALUE_1, constants::VALUE_0,
       constants::VALUE_1, constants::VALUE_0},
      {"pvm_create_default_lpar", constants::VALUE_1, constants::VALUE_1,
       constants::VALUE_1, constants::VALUE_0},
      {"pvm_clear_nvram", constants::VALUE_1, constants::VALUE_2,
       constants::VALUE_1, constants::VALUE_0}}},
    {{"VSYS", "RG"},
     {{"hb_field_core_override", constants::VALUE_32, std::nullopt,
       std::nullopt, std::nullopt}}}};

int VpdTool::readKeyword(
    const std::string& i_vpdPath, const std::string& i_recordName,
    const std::string& i_keywordName, const bool i_onHardware,
    const std::string& i_fileToSave) const noexcept
{
    int l_rc = static_cast<int>(ErrorCode::STANDARD_EXCEPTION);
    try
    {
        std::expected<types::DbusVariantType, ErrorCode> l_keywordValue;
        if (i_onHardware)
        {
            // For hardware read, support both IPZ format (with record) and
            // Keyword format (without record)
            if (i_recordName.empty())
            {
                // Keyword VPD format - read keyword directly
                l_keywordValue =
                    utils::readKeywordFromHardware(i_vpdPath, i_keywordName);
            }
            else
            {
                // IPZ VPD format - read keyword from record
                l_keywordValue = utils::readKeywordFromHardware(
                    i_vpdPath, std::make_tuple(i_recordName, i_keywordName));
            }
        }
        else
        {
            if (i_recordName.empty())
            {
                std::cerr
                    << "Record name is required for DBus read operations.";
                return static_cast<int>(ErrorCode::RECORD_NOT_PROVIDED);
            }

            std::string l_inventoryObjectPath(
                constants::baseInventoryPath + i_vpdPath);

            // Get D-bus name for the given keyword
            const std::string& l_keywordName =
                utils::getDbusPropNameForGivenKw(i_keywordName);
            if (l_keywordName.empty())
            {
                std::cerr << "Invalid keyword given." << std::endl;
                return static_cast<int>(ErrorCode::KEYWORD_NAME_NOT_PROVIDED);
            }

            l_keywordValue = utils::readDbusProperty(
                constants::inventoryManagerService, l_inventoryObjectPath,
                constants::ipzVpdInfPrefix + i_recordName, l_keywordName);
        }

        if (!l_keywordValue.has_value())
        {
            return static_cast<int>(l_keywordValue.error());
        }

        if (const auto l_value =
                std::get_if<types::BinaryVector>(&l_keywordValue.value());
            l_value && !l_value->empty())
        {
            l_rc = l_value->size();
            // ToDo: Print value in both ASCII and hex formats
            const std::string& l_keywordStrValue =
                utils::getPrintableValue(*l_value);

            if (i_fileToSave.empty())
            {
                const auto l_displayRes = utils::displayOnConsole(
                    i_vpdPath, i_keywordName, l_keywordStrValue);

                if (l_displayRes != constants::SUCCESS)
                {
                    return l_displayRes;
                }
            }
            else
            {
                auto l_fileSaveStatus =
                    utils::saveToFile(i_fileToSave, l_keywordStrValue);
                if (l_fileSaveStatus && *l_fileSaveStatus)
                {
                    std::cout
                        << "Value read is saved on the file: " << i_fileToSave
                        << std::endl;
                }
                else
                {
                    std::cerr
                        << "Error while saving the read value on the file: "
                        << i_fileToSave
                        << "\nDisplaying the read value on console"
                        << std::endl;

                    const auto l_displayRes = utils::displayOnConsole(
                        i_vpdPath, i_keywordName, l_keywordStrValue);

                    if (l_displayRes != constants::SUCCESS)
                    {
                        return l_displayRes;
                    }

                    l_rc = static_cast<int>(l_fileSaveStatus.error());
                }
            }
        }
        else
        {
            // TODO: Enable logging when verbose is enabled.
            std::cout << "Invalid data type or empty data received."
                      << std::endl;
        }
    }
    catch (const std::exception& l_ex)
    {
        // TODO: Enable logging when verbose is enabled.
        std::cerr << "Read keyword's value failed for path: " << i_vpdPath
                  << (!i_recordName.empty()
                          ? (std::format(", Record : {}", i_recordName))
                          : "")
                  << ", Keyword: " << i_keywordName
                  << ", error: " << l_ex.what() << std::endl;
        l_rc = static_cast<int>(ErrorCode::STANDARD_EXCEPTION);
    }
    return l_rc;
}

int VpdTool::dumpObject(std::string i_fruPath) const noexcept
{
    try
    {
        // ToDo: For PFuture system take only full path from the user.
        i_fruPath = constants::baseInventoryPath + i_fruPath;

        nlohmann::json l_resultJsonArray = nlohmann::json::array({});
        const auto l_fruJson = getFruProperties(i_fruPath);

        if (!l_fruJson)
        {
            return static_cast<int>(l_fruJson.error());
        }

        if (!l_fruJson.value().empty())
        {
            l_resultJsonArray += l_fruJson.value();

            const auto l_printJsonRes = utils::printJson(l_resultJsonArray);

            if (!l_printJsonRes)
            {
                return static_cast<int>(l_printJsonRes.error());
            }
        }
        else
        {
            std::cout << "FRU [" << i_fruPath
                      << "] is not present in the system" << std::endl;
        }
        return constants::SUCCESS;
    }
    catch (std::exception& l_ex)
    {
        // TODO: Enable logging when verbose is enabled.
        std::cerr << "Dump Object failed for FRU [" << i_fruPath
                  << "], Error: " << l_ex.what() << std::endl;
        return static_cast<int>(ErrorCode::STANDARD_EXCEPTION);
    }
}

template <typename PropertyType>
void VpdTool::populateInterfaceJson(const std::string& i_inventoryObjPath,
                                    const std::string& i_infName,
                                    const std::vector<std::string>& i_propList,
                                    nlohmann::json& io_fruJsonObject) const
{
    nlohmann::json l_interfaceJsonObj = nlohmann::json::object({});

    auto l_readProperties = [i_inventoryObjPath, &l_interfaceJsonObj, i_infName,
                             this](const std::string& i_property) {
        const nlohmann::json l_propertyJsonObj =
            getInventoryPropertyJson<PropertyType>(i_inventoryObjPath,
                                                   i_infName, i_property);
        l_interfaceJsonObj.insert(l_propertyJsonObj.cbegin(),
                                  l_propertyJsonObj.cend());
    };

    std::for_each(i_propList.cbegin(), i_propList.cend(), l_readProperties);

    if (!l_interfaceJsonObj.empty())
    {
        io_fruJsonObject.insert(l_interfaceJsonObj.cbegin(),
                                l_interfaceJsonObj.cend());
    }
}

void VpdTool::populateFruJson(
    const std::string& i_inventoryObjPath, nlohmann::json& io_fruJsonObject,
    const std::vector<std::string>& i_interfaceList) const
{
    for (const auto& l_interface : i_interfaceList)
    {
        if (l_interface == constants::inventoryItemInf)
        {
            const std::vector<std::string> l_properties = {"PrettyName"};
            populateInterfaceJson<std::string>(i_inventoryObjPath,
                                               constants::inventoryItemInf,
                                               l_properties, io_fruJsonObject);
            continue;
        }

        if (l_interface == constants::locationCodeInf)
        {
            const std::vector<std::string> l_properties = {"LocationCode"};
            populateInterfaceJson<std::string>(i_inventoryObjPath,
                                               constants::locationCodeInf,
                                               l_properties, io_fruJsonObject);
            continue;
        }

        if (l_interface == constants::viniInf)
        {
            const std::vector<std::string> l_properties = {"SN", "PN", "CC",
                                                           "FN", "DR"};
            populateInterfaceJson<vpd::types::BinaryVector>(
                i_inventoryObjPath, constants::viniInf, l_properties,
                io_fruJsonObject);
            continue;
        }

        if (l_interface == constants::assetInf)
        {
            if (std::find(i_interfaceList.begin(), i_interfaceList.end(),
                          constants::viniInf) != i_interfaceList.end())
            {
                // The value will be filled from VINI interface. Don't
                // process asset interface.
                continue;
            }

            const std::vector<std::string> l_properties = {
                "Model", "SerialNumber", "SubModel"};

            populateInterfaceJson<std::string>(i_inventoryObjPath,
                                               constants::assetInf,
                                               l_properties, io_fruJsonObject);
            continue;
        }

        if (l_interface == constants::networkInf)
        {
            const std::vector<std::string> l_properties = {"MACAddress"};
            populateInterfaceJson<std::string>(i_inventoryObjPath,
                                               constants::networkInf,
                                               l_properties, io_fruJsonObject);
            continue;
        }

        if (l_interface == constants::pcieSlotInf)
        {
            const std::vector<std::string> l_properties = {"SlotType"};
            populateInterfaceJson<std::string>(i_inventoryObjPath,
                                               constants::pcieSlotInf,
                                               l_properties, io_fruJsonObject);
            continue;
        }

        if (l_interface == constants::slotNumInf)
        {
            const std::vector<std::string> l_properties = {"SlotNumber"};
            populateInterfaceJson<uint64_t>(i_inventoryObjPath,
                                            constants::slotNumInf, l_properties,
                                            io_fruJsonObject);
            continue;
        }

        if (l_interface == constants::i2cDeviceInf)
        {
            const std::vector<std::string> l_properties = {"Address", "Bus"};
            populateInterfaceJson<uint64_t>(i_inventoryObjPath,
                                            constants::i2cDeviceInf,
                                            l_properties, io_fruJsonObject);
            continue;
        }

        if (l_interface == constants::vpdCollectionInterface)
        {
            const std::vector<std::string> l_properties = {"Status"};
            populateInterfaceJson<std::string>(
                i_inventoryObjPath, constants::vpdCollectionInterface,
                l_properties, io_fruJsonObject);
            continue;
        }
    }
}

std::expected<nlohmann::json, ErrorCode> VpdTool::getFruProperties(
    const std::string& i_objectPath) const noexcept
{
    // check if FRU is present in the system
    const auto l_fruPresentResult = isFruPresent(i_objectPath);

    if (!l_fruPresentResult.has_value())
    {
        return std::unexpected(l_fruPresentResult.error());
    }

    if (!l_fruPresentResult.value())
    {
        return nlohmann::json::object_t();
    }

    nlohmann::json l_fruJson = nlohmann::json::object_t({});

    try
    {
        // need to trim out the base inventory path in the FRU JSON.
        const std::string l_displayObjectPath =
            (i_objectPath.find(constants::baseInventoryPath) ==
             std::string::npos)
                ? i_objectPath
                : i_objectPath.substr(strlen(constants::baseInventoryPath));

        l_fruJson.emplace(l_displayObjectPath, nlohmann::json::object_t({}));

        auto& l_fruObject = l_fruJson[l_displayObjectPath];

        const auto l_mapperResp = utils::GetServiceInterfacesForObject(
            i_objectPath, std::vector<std::string>{});

        if (!l_mapperResp)
        {
            return std::unexpected(l_mapperResp.error());
        }

        for (const auto& [l_service, l_interfaceList] : l_mapperResp.value())
        {
            if (l_service != constants::inventoryManagerService)
            {
                continue;
            }
            populateFruJson(i_objectPath, l_fruObject, l_interfaceList);
        }

        const auto l_typePropertyJson = getFruTypeProperty(i_objectPath);

        if (!l_typePropertyJson)
        {
            return std::unexpected(l_typePropertyJson.error());
        }

        if (!l_typePropertyJson.value().empty())
        {
            l_fruObject.insert(l_typePropertyJson.value().cbegin(),
                               l_typePropertyJson.value().cend());
        }

        // insert FRU "TYPE"
        l_fruObject.emplace("TYPE", "FRU");
    }
    catch (const std::exception& l_ex)
    {
        std::cerr << std::format(
            "Failed to get FRU property JSON for path [{}]. Error : {}",
            i_objectPath, l_ex.what());
        return std::unexpected(ErrorCode::STANDARD_EXCEPTION);
    }

    return l_fruJson;
}

template <typename PropertyType>
nlohmann::json VpdTool::getInventoryPropertyJson(
    const std::string& i_objectPath, const std::string& i_interface,
    const std::string& i_propertyName) const noexcept
{
    nlohmann::json l_resultInJson = nlohmann::json::object({});
    try
    {
        auto l_keyWordValue =
            utils::readDbusProperty(constants::inventoryManagerService,
                                    i_objectPath, i_interface, i_propertyName);

        if (!l_keyWordValue.has_value())
        {
            return l_resultInJson;
        }

        if (const auto l_value =
                std::get_if<PropertyType>(&l_keyWordValue.value()))
        {
            if constexpr (std::is_same<PropertyType, std::string>::value)
            {
                l_resultInJson.emplace(i_propertyName, *l_value);
            }
            else if constexpr (std::is_same<PropertyType, bool>::value)
            {
                l_resultInJson.emplace(i_propertyName,
                                       *l_value ? "true" : "false");
            }
            else if constexpr (std::is_same<PropertyType,
                                            types::BinaryVector>::value)
            {
                const std::string& l_keywordStrValue =
                    vpd::utils::getPrintableValue(*l_value);

                l_resultInJson.emplace(i_propertyName, l_keywordStrValue);
            }
            else if constexpr (std::is_same<PropertyType, uint32_t>::value)
            {
                l_resultInJson.emplace(i_propertyName,
                                       std::to_string(*l_value));
            }
            else if constexpr (std::is_same<PropertyType, uint64_t>::value)
            {
                l_resultInJson.emplace(i_propertyName,
                                       std::to_string(*l_value));
            }
        }
        else
        {
            // TODO: Enable logging when verbose is enabled.
            std::cerr
                << std::format(
                       "Invalid data type received for property [{}] on interface [{}] at object path [{}].",
                       i_propertyName, i_interface, i_objectPath)
                << std::endl;
        }
    }
    catch (const std::exception& l_ex)
    {
        // TODO: Enable logging when verbose is enabled.
        std::cerr << "Read " << i_propertyName
                  << " value for FRU path: " << i_objectPath
                  << ", failed with exception: " << l_ex.what() << std::endl;
    }
    return l_resultInJson;
}

int VpdTool::fixSystemVpd() const noexcept
{
    int l_rc = constants::FAILURE;

    nlohmann::json l_backupRestoreCfgJsonObj = getBackupRestoreCfgJsonObj();
    if (!fetchKeywordInfo(l_backupRestoreCfgJsonObj))
    {
        return l_rc;
    }

    printSystemVpd(l_backupRestoreCfgJsonObj);

    do
    {
        printFixSystemVpdOption(types::UserOption::UseBackupDataForAll);
        printFixSystemVpdOption(
            types::UserOption::UseSystemBackplaneDataForAll);
        printFixSystemVpdOption(types::UserOption::MoreOptions);
        printFixSystemVpdOption(types::UserOption::Exit);

        int l_userSelectedOption = types::UserOption::Exit;
        std::cin >> l_userSelectedOption;

        std::cout << std::endl << std::string(191, '=') << std::endl;

        if (types::UserOption::UseBackupDataForAll == l_userSelectedOption)
        {
            l_rc = updateAllKeywords(l_backupRestoreCfgJsonObj, true);
            break;
        }
        else if (types::UserOption::UseSystemBackplaneDataForAll ==
                 l_userSelectedOption)
        {
            l_rc = updateAllKeywords(l_backupRestoreCfgJsonObj, false);
            break;
        }
        else if (types::UserOption::MoreOptions == l_userSelectedOption)
        {
            l_rc = handleMoreOption(l_backupRestoreCfgJsonObj);
            break;
        }
        else if (types::UserOption::Exit == l_userSelectedOption)
        {
            std::cout << "Exit successfully" << std::endl;
            break;
        }
        else
        {
            std::cout << "Provide a valid option. Retry." << std::endl;
        }
    } while (true);

    return l_rc;
}

int VpdTool::writeKeyword(
    std::string i_vpdPath, const std::string& i_recordName,
    const std::string& i_keywordName, const std::string& i_keywordValue,
    const bool i_onHardware) const noexcept
{
    int l_rc = static_cast<int>(ErrorCode::STANDARD_EXCEPTION);
    try
    {
        if (i_vpdPath.empty() || i_keywordName.empty() ||
            i_keywordValue.empty())
        {
            std::cerr << "Received input is empty." << std::endl;
            return static_cast<int>(ErrorCode::INVALID_INPUT_PARAMETER);
        }

        const auto& l_binaryVector = utils::convertToBinary(i_keywordValue);

        if (!l_binaryVector)
        {
            std::cerr << "Failed to convert value [" << i_keywordValue
                      << "] into binary vector" << std::endl;
            return static_cast<int>(l_binaryVector.error());
        }

        if (i_onHardware)
        {
            types::WriteVpdParams l_paramsToWrite;
            if (i_recordName.empty())
            {
                l_paramsToWrite =
                    std::make_tuple(i_keywordName, l_binaryVector.value());
            }
            else
            {
                l_paramsToWrite = std::make_tuple(i_recordName, i_keywordName,
                                                  l_binaryVector.value());
            }

            l_rc = utils::writeKeywordOnHardware(i_vpdPath, l_paramsToWrite);
        }
        else
        {
            if (i_recordName.empty())
            {
                std::cerr
                    << "Record name is required for DBus write operations."
                    << std::endl;
                return static_cast<int>(ErrorCode::RECORD_NOT_PROVIDED);
            }

            i_vpdPath = constants::baseInventoryPath + i_vpdPath;

            // Check if record is part of inventory item and retrive the base
            // inventory path of the FRU from the JSON, as vpd-manager service
            // D-Bus method "updateKeyword" accepts only the base inventory path
            // to update keyword.
            const auto l_isRecordPartOfFru =
                utils::validateRecordAndGetBaseInventoryPath(i_vpdPath,
                                                             i_recordName);

            if (!l_isRecordPartOfFru.has_value())
            {
                if (l_isRecordPartOfFru.error() == ErrorCode::NOT_ALLOWED)
                {
                    std::cerr << std::format(
                        "Record [{}] is not part of the inventory path [{}]. Cannot update keyword.\n",
                        i_recordName, i_vpdPath);
                }

                return static_cast<int>(l_isRecordPartOfFru.error());
            }

            auto l_paramsToWrite = std::make_tuple(i_recordName, i_keywordName,
                                                   l_binaryVector.value());
            l_rc = utils::writeKeyword(l_isRecordPartOfFru.value(),
                                       l_paramsToWrite);
        }

        if (l_rc <= 0)
        {
            std::cerr << std::format(
                "Failed to update keyword [{}{}] for path [{}]. DBus call failed.\n",
                (!i_recordName.empty() ? std::format("{} : ", i_recordName)
                                       : ""),
                i_keywordName, i_vpdPath);
            return static_cast<int>(ErrorCode::DBUS_CALL_FAILED);
        }

        const std::string& l_recordKeywordName = std::format(
            "{}{}",
            (!i_recordName.empty() ? std::format("{} : ", i_recordName) : ""),
            i_keywordName);

        std::cout << std::format(
                         "{} bytes updated successfully on path {} for [{}]",
                         l_rc, i_vpdPath, l_recordKeywordName)
                  << std::endl;
        return l_rc;
    }
    catch (const std::exception& l_ex)
    {
        // TODO: Enable log when verbose is enabled.
        std::cerr << "Write keyword's value for path: " << i_vpdPath
                  << (!i_recordName.empty()
                          ? std::format(", Record : {}", i_recordName)
                          : "")
                  << ", Keyword: " << i_keywordName
                  << " is failed. Exception: " << l_ex.what() << std::endl;
        return static_cast<int>(ErrorCode::STANDARD_EXCEPTION);
    }
}

nlohmann::json VpdTool::getBackupRestoreCfgJsonObj() const noexcept
{
    nlohmann::json l_parsedBackupRestoreJson{};
    try
    {
        auto l_parsedSystemJsonRes =
            utils::getParsedJson(INVENTORY_JSON_SYM_LINK);

        if (!l_parsedSystemJsonRes.has_value())
        {
            return l_parsedBackupRestoreJson;
        }

        const auto& l_parsedSystemJson = l_parsedSystemJsonRes.value();
        // check for mandatory fields at this point itself.
        if (!l_parsedSystemJson.contains("backupRestoreConfigPath"))
        {
            throw std::runtime_error(
                "backupRestoreConfigPath tag is missing from system config JSON : " +
                std::string(INVENTORY_JSON_SYM_LINK));
        }

        const auto l_parsedBackupRestoreJsonRes =
            utils::getParsedJson(l_parsedSystemJson["backupRestoreConfigPath"]);

        if (!l_parsedBackupRestoreJsonRes.has_value())
        {
            return l_parsedBackupRestoreJson;
        }

        l_parsedBackupRestoreJson = l_parsedBackupRestoreJsonRes.value();
    }
    catch (const std::exception& l_ex)
    {
        // TODO: Enable logging when verbose is enabled.
        std::cerr << l_ex.what() << std::endl;
    }

    return l_parsedBackupRestoreJson;
}

int VpdTool::cleanSystemVpd(bool i_syncBiosAttributesRequired) const noexcept
{
    try
    {
        // In order to do syncBiosAttributes, we need BIOS Config Manager
        // service up and running
        if (i_syncBiosAttributesRequired &&
            !utils::isServiceRunning(constants::biosConfigMgrService))
        {
            std::cerr
                << "Cannot sync BIOS attributes as BIOS Config Manager service is not running."
                << std::endl;
            return constants::FAILURE;
        }

        // get the keyword map from backup_restore json
        // iterate through the keyword map get default value of
        // l_keywordName.
        // use writeKeyword API to update default value on hardware,
        // backup and D - Bus.
        const nlohmann::json l_parsedBackupRestoreJson =
            getBackupRestoreCfgJsonObj();

        // check for mandatory tags
        if (l_parsedBackupRestoreJson.contains("source") &&
            l_parsedBackupRestoreJson.contains("backupMap") &&
            l_parsedBackupRestoreJson["source"].contains("hardwarePath") &&
            l_parsedBackupRestoreJson["backupMap"].is_array())
        {
            // get the source hardware path
            const auto& l_hardwarePath =
                l_parsedBackupRestoreJson["source"]["hardwarePath"];

            // iterate through the backup map
            for (const auto& l_aRecordKwInfo :
                 l_parsedBackupRestoreJson["backupMap"])
            {
                // check if Manufacturing Reset is required for this entry
                const bool l_isMfgCleanRequired =
                    l_aRecordKwInfo.value("isManufactureResetRequired", false);

                if (l_isMfgCleanRequired)
                {
                    // get the Record name and Keyword name
                    const std::string& l_srcRecordName =
                        l_aRecordKwInfo.value("sourceRecord", "");
                    const std::string& l_srcKeywordName =
                        l_aRecordKwInfo.value("sourceKeyword", "");

                    // validate the Record name, Keyword name and the
                    // defaultValue
                    if (!l_srcRecordName.empty() && !l_srcKeywordName.empty() &&
                        l_aRecordKwInfo.contains("defaultValue") &&
                        l_aRecordKwInfo["defaultValue"].is_array())
                    {
                        // check if this keyword is used for backing up BIOS
                        // attribute
                        const bool l_isUsedForBiosAttributeBackup =
                            l_aRecordKwInfo.value("isBiosSyncRequired", false);

                        const types::BinaryVector l_keywordValueToUpdate =
                            (i_syncBiosAttributesRequired &&
                             l_isUsedForBiosAttributeBackup)
                                ? getVpdValueInBiosConfigManager(
                                      l_srcRecordName, l_srcKeywordName)
                                : l_aRecordKwInfo["defaultValue"]
                                      .get<types::BinaryVector>();

                        if (l_keywordValueToUpdate.empty())
                        {
                            std::cerr << "Failed to update " << l_srcRecordName
                                      << ":" << l_srcKeywordName
                                      << " . Keyword value to update is empty"
                                      << std::endl;
                            continue;
                        }

                        // update the Keyword with default value, use D-Bus
                        // method UpdateKeyword exposed by vpd-manager.
                        // Note: writing to all paths (Primary EEPROM path,
                        // Secondary EEPROM path, D-Bus cache and Backup path)
                        // is the responsibility of vpd-manager's UpdateKeyword
                        // API
                        if (constants::FAILURE ==
                            utils::writeKeyword(
                                l_hardwarePath,
                                std::make_tuple(l_srcRecordName,
                                                l_srcKeywordName,
                                                l_keywordValueToUpdate)))
                        {
                            // TODO: Enable logging when verbose
                            // is enabled.
                            std::cerr << "Failed to update " << l_srcRecordName
                                      << ":" << l_srcKeywordName << std::endl;
                        }
                    }
                    else
                    {
                        std::cerr
                            << "Unrecognized Entry Record [" << l_srcRecordName
                            << "] Keyword [" << l_srcKeywordName
                            << "] in Backup Restore JSON backup map"
                            << std::endl;
                    }
                } // mfgClean required check
            } // keyword list loop
        }
        else // backupRestoreJson is not valid
        {
            std::cerr << "Backup Restore JSON is not valid" << std::endl;
        }

        // success/failure message
        std::cout << "The critical keywords from system backplane VPD has "
                     "been reset successfully."
                  << std::endl;

    } // try block end
    catch (const std::exception& l_ex)
    {
        // TODO: Enable logging when verbose is enabled.
        std::cerr
            << "Manufacturing reset on system vpd keywords is unsuccessful. Error : "
            << l_ex.what() << std::endl;
    }
    return constants::SUCCESS;
}

bool VpdTool::fetchKeywordInfo(nlohmann::json& io_parsedJsonObj) const noexcept
{
    bool l_returnValue = false;
    try
    {
        if (io_parsedJsonObj.empty() || !io_parsedJsonObj.contains("source") ||
            !io_parsedJsonObj.contains("destination") ||
            !io_parsedJsonObj.contains("backupMap"))
        {
            throw std::runtime_error("Invalid JSON");
        }

        std::string l_srcVpdPath;
        std::string l_dstVpdPath;

        bool l_isSourceOnHardware = false;
        if (l_srcVpdPath = io_parsedJsonObj["source"].value("hardwarePath", "");
            !l_srcVpdPath.empty())
        {
            l_isSourceOnHardware = true;
        }
        else if (l_srcVpdPath =
                     io_parsedJsonObj["source"].value("inventoryPath", "");
                 l_srcVpdPath.empty())
        {
            throw std::runtime_error("Source path is empty in JSON");
        }

        bool l_isDestinationOnHardware = false;
        if (l_dstVpdPath =
                io_parsedJsonObj["destination"].value("hardwarePath", "");
            !l_dstVpdPath.empty())
        {
            l_isDestinationOnHardware = true;
        }
        else if (l_dstVpdPath =
                     io_parsedJsonObj["destination"].value("inventoryPath", "");
                 l_dstVpdPath.empty())
        {
            throw std::runtime_error("Destination path is empty in JSON");
        }

        for (auto& l_aRecordKwInfo : io_parsedJsonObj["backupMap"])
        {
            const std::string& l_srcRecordName =
                l_aRecordKwInfo.value("sourceRecord", "");
            const std::string& l_srcKeywordName =
                l_aRecordKwInfo.value("sourceKeyword", "");
            const std::string& l_dstRecordName =
                l_aRecordKwInfo.value("destinationRecord", "");
            const std::string& l_dstKeywordName =
                l_aRecordKwInfo.value("destinationKeyword", "");

            if (l_srcRecordName.empty() || l_dstRecordName.empty() ||
                l_srcKeywordName.empty() || l_dstKeywordName.empty())
            {
                // TODO: Enable logging when verbose is enabled.
                std::cout << "Record or keyword not found in the JSON."
                          << std::endl;
                continue;
            }

            std::expected<types::DbusVariantType, ErrorCode> l_srcKwdValue;
            if (l_isSourceOnHardware)
            {
                l_srcKwdValue = utils::readKeywordFromHardware(
                    l_srcVpdPath,
                    std::make_tuple(l_srcRecordName, l_srcKeywordName));
            }
            else
            {
                l_srcKwdValue = utils::readDbusProperty(
                    constants::inventoryManagerService, l_srcVpdPath,
                    constants::ipzVpdInfPrefix + l_srcRecordName,
                    l_srcKeywordName);
            }

            if (!l_srcKwdValue.has_value())
            {
                continue;
            }

            if (auto l_srcKeywordValue =
                    std::get_if<types::BinaryVector>(&l_srcKwdValue.value());
                l_srcKeywordValue && !l_srcKeywordValue->empty())
            {
                l_aRecordKwInfo["sourcekeywordValue"] = *l_srcKeywordValue;
            }
            else
            {
                // TODO: Enable logging when verbose is enabled.
                std::cout
                    << "Invalid data type or empty data received, for source record: "
                    << l_srcRecordName << ", keyword: " << l_srcKeywordName
                    << std::endl;
                continue;
            }

            std::expected<types::DbusVariantType, ErrorCode> l_dstKwdValue;
            if (l_isDestinationOnHardware)
            {
                l_dstKwdValue = utils::readKeywordFromHardware(
                    l_dstVpdPath,
                    std::make_tuple(l_dstRecordName, l_dstKeywordName));
            }
            else
            {
                l_dstKwdValue = utils::readDbusProperty(
                    constants::inventoryManagerService, l_dstVpdPath,
                    constants::ipzVpdInfPrefix + l_dstRecordName,
                    l_dstKeywordName);
            }

            if (!l_dstKwdValue.has_value())
            {
                continue;
            }

            if (auto l_dstKeywordValue =
                    std::get_if<types::BinaryVector>(&l_dstKwdValue.value());
                l_dstKeywordValue && !l_dstKeywordValue->empty())
            {
                l_aRecordKwInfo["destinationkeywordValue"] = *l_dstKeywordValue;
            }
            else
            {
                // TODO: Enable logging when verbose is enabled.
                std::cout
                    << "Invalid data type or empty data received, for destination record: "
                    << l_dstRecordName << ", keyword: " << l_dstKeywordName
                    << std::endl;
                continue;
            }
        }

        l_returnValue = true;
    }
    catch (const std::exception& l_ex)
    {
        // TODO: Enable logging when verbose is enabled.
        std::cerr << l_ex.what() << std::endl;
    }

    return l_returnValue;
}

std::expected<nlohmann::json, ErrorCode> VpdTool::getFruTypeProperty(
    const std::string& i_objectPath) const noexcept
{
    nlohmann::json l_resultInJson = nlohmann::json::object({});
    std::vector<std::string> l_pimInfList;

    auto l_serviceInfMaprResult = utils::GetServiceInterfacesForObject(
        i_objectPath, std::vector<std::string>{constants::inventoryItemInf});

    if (!l_serviceInfMaprResult)
    {
        return std::unexpected(l_serviceInfMaprResult.error());
    }

    auto l_serviceInfMap = l_serviceInfMaprResult.value();
    if (l_serviceInfMap.contains(constants::inventoryManagerService))
    {
        l_pimInfList = l_serviceInfMap[constants::inventoryManagerService];

        // iterate through the list and find
        // "xyz.openbmc_project.Inventory.Item.*"
        for (const auto& l_interface : l_pimInfList)
        {
            if (l_interface.find(constants::inventoryItemInf) !=
                    std::string::npos &&
                l_interface.length() >
                    std::string(constants::inventoryItemInf).length())
            {
                l_resultInJson.emplace("type", l_interface);
            }
        }
    }
    return l_resultInJson;
}

std::expected<bool, ErrorCode> VpdTool::isFruPresent(
    const std::string& i_objectPath) const noexcept
{
    bool l_returnValue{false};
    try
    {
        auto l_keywordValue = utils::readDbusProperty(
            constants::inventoryManagerService, i_objectPath,
            constants::inventoryItemInf, "Present");

        if (!l_keywordValue.has_value())
        {
            return std::unexpected(l_keywordValue.error());
        }

        if (const auto l_value = std::get_if<bool>(&l_keywordValue.value()))
        {
            l_returnValue = *l_value;
        }
    }
    catch (const std::runtime_error& l_ex)
    {
        // TODO: Enable logging when verbose is enabled.
        std::cerr << "Failed to check \"Present\" property for FRU "
                  << i_objectPath << " Error: " << l_ex.what() << std::endl;
        return std::unexpected(ErrorCode::STANDARD_EXCEPTION);
    }
    return l_returnValue;
}

void VpdTool::printFixSystemVpdOption(
    const types::UserOption& i_option) const noexcept
{
    switch (i_option)
    {
        case types::UserOption::Exit:
            std::cout << "Enter 0 => To exit successfully : ";
            break;
        case types::UserOption::UseBackupDataForAll:
            std::cout << "Enter 1 => If you choose the data on backup for all "
                         "mismatching record-keyword pairs"
                      << std::endl;
            break;
        case types::UserOption::UseSystemBackplaneDataForAll:
            std::cout << "Enter 2 => If you choose the data on primary for all "
                         "mismatching record-keyword pairs"
                      << std::endl;
            break;
        case types::UserOption::MoreOptions:
            std::cout << "Enter 3 => If you wish to explore more options"
                      << std::endl;
            break;
        case types::UserOption::UseBackupDataForCurrent:
            std::cout << "Enter 4 => If you choose the data on backup as the "
                         "right value"
                      << std::endl;
            break;
        case types::UserOption::UseSystemBackplaneDataForCurrent:
            std::cout << "Enter 5 => If you choose the data on primary as the "
                         "right value"
                      << std::endl;
            break;
        case types::UserOption::NewValueOnBoth:
            std::cout
                << "Enter 6 => If you wish to enter a new value to update "
                   "both on backup and primary"
                << std::endl;
            break;
        case types::UserOption::SkipCurrent:
            std::cout << "Enter 7 => If you wish to skip the above "
                         "record-keyword pair"
                      << std::endl;
            break;
    }
}

int VpdTool::dumpInventory(std::optional<int> i_chassisId,
                           bool i_dumpTable) const noexcept
{
    int l_rc{constants::FAILURE};

    try
    {
        // Base inventory path, overridden with the chassis path when a chassis
        // id is provided.
        std::string l_baseInventoryPath = constants::baseInventoryPath;

        if (i_chassisId)
        {
            const auto l_chassisPath =
                utils::validateChassisPath(i_chassisId.value());

            if (!l_chassisPath)
            {
                return static_cast<int>(l_chassisPath.error());
            }

            const auto l_fruPresentResult = isFruPresent(l_chassisPath.value());

            if (!l_fruPresentResult.has_value())
            {
                return static_cast<int>(l_fruPresentResult.error());
            }

            if (!l_fruPresentResult.value())
            {
                std::cout << std::format("Chassis [{}] is not present.",
                                         l_chassisPath.value())
                          << std::endl;
                return constants::SUCCESS;
            }

            l_baseInventoryPath = l_chassisPath.value();
        }

        const auto l_objectPaths = utils::GetSubTreePaths(
            l_baseInventoryPath, 0,
            std::vector<std::string>{constants::inventoryItemInf});

        if (!l_objectPaths)
        {
            return static_cast<int>(l_objectPaths.error());
        }

        if (l_objectPaths.value().empty())
        {
            return constants::SUCCESS;
        }

        nlohmann::json l_resultInJson = nlohmann::json::array({});

        std::for_each(
            l_objectPaths.value().begin(), l_objectPaths.value().end(),
            [&](const auto& l_objectPath) {
                const auto l_fruJsonResult = getFruProperties(l_objectPath);

                if (!l_fruJsonResult)
                {
                    return;
                }

                auto l_fruJson = l_fruJsonResult.value();

                if (!l_fruJson.empty())
                {
                    if (l_resultInJson.empty())
                    {
                        l_resultInJson += l_fruJson;
                    }
                    else
                    {
                        l_resultInJson.at(0).insert(l_fruJson.cbegin(),
                                                    l_fruJson.cend());
                    }
                }
            });

        if (i_dumpTable)
        {
            // create Table object
            Table l_inventoryTable{};

            // columns to be populated in the Inventory table
            const std::vector<types::TableColumnNameSizePair> l_tableColumns = {
                {"FRU", 35},          {"CC", 6},  {"DR", 10},
                {"LocationCode", 25}, {"PN", 10}, {"PrettyName", 35},
                {"SubModel", 10},     {"SN", 15}, {"type", 40},
                {"Status", 40}};

            types::TableInputData l_tableData;

            // First prepare the Table Columns
            for (const auto& l_column : l_tableColumns)
            {
                if (constants::FAILURE ==
                    l_inventoryTable.addColumn(l_column.first, l_column.second))
                {
                    // TODO: Enable logging when verbose is enabled.
                    std::cerr << "Failed to add column " << l_column.first
                              << " in Inventory Table." << std::endl;
                }
            }

            // iterate through the json array
            for (const auto& l_fruEntry : l_resultInJson[0].items())
            {
                // if object path ends in "unit([0-9][0-9]?)", skip adding
                // the object path in the table
                if (std::regex_search(l_fruEntry.key(),
                                      std::regex("unit([0-9][0-9]?)")))
                {
                    continue;
                }

                std::vector<std::string> l_row;
                for (const auto& l_column : l_tableColumns)
                {
                    const auto& l_fruJson = l_fruEntry.value();

                    if (l_column.first == "FRU")
                    {
                        l_row.push_back(l_fruEntry.key());
                    }
                    else
                    {
                        if (l_fruJson.contains(l_column.first))
                        {
                            l_row.push_back(l_fruJson[l_column.first]);
                        }
                        else
                        {
                            l_row.push_back("");
                        }
                    }
                }

                l_tableData.push_back(l_row);
            }

            l_rc = l_inventoryTable.print(l_tableData, true);
        }
        else
        {
            // print JSON to console
            const auto l_printJsonRes = utils::printJson(l_resultInJson);

            if (!l_printJsonRes)
            {
                return static_cast<int>(l_printJsonRes.error());
            }

            l_rc = constants::SUCCESS;
        }
    }
    catch (const std::exception& l_ex)
    {
        // TODO: Enable logging when verbose is enabled.
        std::cerr << "Dump inventory failed. Error: " << l_ex.what()
                  << std::endl;
    }
    return l_rc;
}

void VpdTool::printSystemVpd(
    const nlohmann::json& i_parsedJsonObj) const noexcept
{
    if (i_parsedJsonObj.empty() || !i_parsedJsonObj.contains("backupMap"))
    {
        // TODO: Enable logging when verbose is enabled.
        std::cerr << "Invalid JSON to print system VPD" << std::endl;
    }

    std::string l_outline(191, '=');
    std::cout << "\nRestorable record-keyword pairs and their data on backup & "
                 "primary.\n\n"
              << l_outline << std::endl;

    std::cout << std::left << std::setw(6) << "S.No" << std::left
              << std::setw(8) << "Record" << std::left << std::setw(9)
              << "Keyword" << std::left << std::setw(75) << "Data On Backup"
              << std::left << std::setw(75) << "Data On Primary" << std::left
              << std::setw(14) << "Data Mismatch\n"
              << l_outline << std::endl;

    uint8_t l_slNum = 0;

    for (const auto& l_aRecordKwInfo : i_parsedJsonObj["backupMap"])
    {
        if (l_aRecordKwInfo.contains("sourceRecord") ||
            l_aRecordKwInfo.contains("sourceKeyword") ||
            l_aRecordKwInfo.contains("destinationkeywordValue") ||
            l_aRecordKwInfo.contains("sourcekeywordValue"))
        {
            std::string l_mismatchFound{
                (l_aRecordKwInfo["destinationkeywordValue"] !=
                 l_aRecordKwInfo["sourcekeywordValue"])
                    ? "YES"
                    : "NO"};

            std::string l_splitLine(191, '-');

            try
            {
                std::cout << std::left << std::setw(6)
                          << static_cast<int>(++l_slNum) << std::left
                          << std::setw(8)
                          << l_aRecordKwInfo.value("sourceRecord", "")
                          << std::left << std::setw(9)
                          << l_aRecordKwInfo.value("sourceKeyword", "")
                          << std::left << std::setw(75) << std::setfill(' ')
                          << utils::getPrintableValue(
                                 l_aRecordKwInfo["destinationkeywordValue"])
                          << std::left << std::setw(75) << std::setfill(' ')
                          << utils::getPrintableValue(
                                 l_aRecordKwInfo["sourcekeywordValue"])
                          << std::left << std::setw(14) << l_mismatchFound
                          << '\n'
                          << l_splitLine << std::endl;
            }
            catch (const std::exception& l_ex)
            {
                // TODO: Enable logging when verbose is enabled.
                std::cerr << l_ex.what() << std::endl;
            }
        }
    }
}

int VpdTool::updateAllKeywords(const nlohmann::json& i_parsedJsonObj,
                               bool i_useBackupData) const noexcept
{
    int l_rc = constants::FAILURE;

    if (i_parsedJsonObj.empty() || !i_parsedJsonObj.contains("source") ||
        !i_parsedJsonObj.contains("backupMap"))
    {
        // TODO: Enable logging when verbose is enabled.
        std::cerr << "Invalid JSON" << std::endl;
        return l_rc;
    }

    std::string l_srcVpdPath;
    if (auto l_vpdPath = i_parsedJsonObj["source"].value("hardwarePath", "");
        !l_vpdPath.empty())
    {
        l_srcVpdPath = l_vpdPath;
    }
    else if (auto l_vpdPath =
                 i_parsedJsonObj["source"].value("inventoryPath", "");
             !l_vpdPath.empty())
    {
        l_srcVpdPath = l_vpdPath;
    }
    else
    {
        // TODO: Enable logging when verbose is enabled.
        std::cerr << "source path information is missing in JSON" << std::endl;
        return l_rc;
    }

    bool l_anyMismatchFound = false;
    for (const auto& l_aRecordKwInfo : i_parsedJsonObj["backupMap"])
    {
        if (!l_aRecordKwInfo.contains("sourceRecord") ||
            !l_aRecordKwInfo.contains("sourceKeyword") ||
            !l_aRecordKwInfo.contains("destinationkeywordValue") ||
            !l_aRecordKwInfo.contains("sourcekeywordValue"))
        {
            // TODO: Enable logging when verbose is enabled.
            std::cerr << "Missing required information in the JSON"
                      << std::endl;
            continue;
        }

        if (l_aRecordKwInfo["sourcekeywordValue"] !=
            l_aRecordKwInfo["destinationkeywordValue"])
        {
            l_anyMismatchFound = true;

            auto l_keywordValue =
                i_useBackupData ? l_aRecordKwInfo["destinationkeywordValue"]
                                : l_aRecordKwInfo["sourcekeywordValue"];

            auto l_paramsToWrite = std::make_tuple(
                l_aRecordKwInfo["sourceRecord"],
                l_aRecordKwInfo["sourceKeyword"], l_keywordValue);

            try
            {
                l_rc = utils::writeKeyword(l_srcVpdPath, l_paramsToWrite);
                if (l_rc > 0)
                {
                    l_rc = constants::SUCCESS;
                }
            }
            catch (const std::exception& l_ex)
            {
                // TODO: Enable logging when verbose is enabled.
                std::cerr << "write keyword failed for record: "
                          << l_aRecordKwInfo["sourceRecord"]
                          << ", keyword: " << l_aRecordKwInfo["sourceKeyword"]
                          << ", error: " << l_ex.what() << std::ends;
            }
        }
    }

    std::string l_dataUsed =
        (i_useBackupData ? "data from backup" : "data from primary VPD");
    if (l_anyMismatchFound)
    {
        std::cout << "Data updated successfully for all mismatching "
                     "record-keyword pairs by choosing their corresponding "
                  << l_dataUsed << ". Exit successfully." << std::endl;
    }
    else
    {
        std::cout << "No mismatch found for any of the above mentioned "
                     "record-keyword pair. Exit successfully."
                  << std::endl;
    }

    return l_rc;
}

int VpdTool::handleMoreOption(
    const nlohmann::json& i_parsedJsonObj) const noexcept
{
    int l_rc = constants::FAILURE;

    try
    {
        if (i_parsedJsonObj.empty() || !i_parsedJsonObj.contains("backupMap"))
        {
            throw std::runtime_error("Invalid JSON");
        }

        std::string l_srcVpdPath;

        if (auto l_vpdPath =
                i_parsedJsonObj["source"].value("hardwarePath", "");
            !l_vpdPath.empty())
        {
            l_srcVpdPath = l_vpdPath;
        }
        else if (auto l_vpdPath =
                     i_parsedJsonObj["source"].value("inventoryPath", "");
                 !l_vpdPath.empty())
        {
            l_srcVpdPath = l_vpdPath;
        }
        else
        {
            throw std::runtime_error(
                "source path information is missing in JSON");
        }

        auto updateKeywordValue =
            [](std::string io_vpdPath, const std::string& i_recordName,
               const std::string& i_keywordName,
               const types::BinaryVector& i_keywordValue) -> int {
            int l_rc = constants::FAILURE;

            try
            {
                auto l_paramsToWrite = std::make_tuple(
                    i_recordName, i_keywordName, i_keywordValue);
                l_rc = utils::writeKeyword(io_vpdPath, l_paramsToWrite);

                if (l_rc > 0)
                {
                    std::cout << std::endl
                              << "Data updated successfully." << std::endl;
                }
            }
            catch (const std::exception& l_ex)
            {
                // TODO: Enable log when verbose is enabled.
                std::cerr << l_ex.what() << std::endl;
            }
            return l_rc;
        };

        do
        {
            int l_slNum = 0;
            bool l_exit = false;

            for (const auto& l_aRecordKwInfo : i_parsedJsonObj["backupMap"])
            {
                if (!l_aRecordKwInfo.contains("sourceRecord") ||
                    !l_aRecordKwInfo.contains("sourceKeyword") ||
                    !l_aRecordKwInfo.contains("destinationkeywordValue") ||
                    !l_aRecordKwInfo.contains("sourcekeywordValue"))
                {
                    // TODO: Enable logging when verbose is enabled.
                    std::cerr
                        << "Source or destination information is missing in the JSON."
                        << std::endl;
                    continue;
                }

                const std::string l_mismatchFound{
                    (l_aRecordKwInfo["sourcekeywordValue"] !=
                     l_aRecordKwInfo["destinationkeywordValue"])
                        ? "YES"
                        : "NO"};

                std::cout << std::endl
                          << std::left << std::setw(6) << "S.No" << std::left
                          << std::setw(8) << "Record" << std::left
                          << std::setw(9) << "Keyword" << std::left
                          << std::setw(75) << std::setfill(' ') << "Backup Data"
                          << std::left << std::setw(75) << std::setfill(' ')
                          << "Primary Data" << std::left << std::setw(14)
                          << "Data Mismatch" << std::endl;

                std::cout << std::left << std::setw(6)
                          << static_cast<int>(++l_slNum) << std::left
                          << std::setw(8)
                          << l_aRecordKwInfo.value("sourceRecord", "")
                          << std::left << std::setw(9)
                          << l_aRecordKwInfo.value("sourceKeyword", "")
                          << std::left << std::setw(75) << std::setfill(' ')
                          << utils::getPrintableValue(
                                 l_aRecordKwInfo["destinationkeywordValue"])
                          << std::left << std::setw(75) << std::setfill(' ')
                          << utils::getPrintableValue(
                                 l_aRecordKwInfo["sourcekeywordValue"])
                          << std::left << std::setw(14) << l_mismatchFound
                          << std::endl;

                std::cout << std::string(191, '=') << std::endl;

                if (constants::STR_CMP_SUCCESS ==
                    l_mismatchFound.compare("YES"))
                {
                    printFixSystemVpdOption(
                        types::UserOption::UseBackupDataForCurrent);
                    printFixSystemVpdOption(
                        types::UserOption::UseSystemBackplaneDataForCurrent);
                    printFixSystemVpdOption(types::UserOption::NewValueOnBoth);
                    printFixSystemVpdOption(types::UserOption::SkipCurrent);
                    printFixSystemVpdOption(types::UserOption::Exit);
                }
                else
                {
                    std::cout << "No mismatch found." << std::endl << std::endl;
                    printFixSystemVpdOption(types::UserOption::NewValueOnBoth);
                    printFixSystemVpdOption(types::UserOption::SkipCurrent);
                    printFixSystemVpdOption(types::UserOption::Exit);
                }

                int l_userSelectedOption = types::UserOption::Exit;
                std::cin >> l_userSelectedOption;

                if (types::UserOption::UseBackupDataForCurrent ==
                    l_userSelectedOption)
                {
                    l_rc = updateKeywordValue(
                        l_srcVpdPath, l_aRecordKwInfo["sourceRecord"],
                        l_aRecordKwInfo["sourceKeyword"],
                        l_aRecordKwInfo["destinationkeywordValue"]);
                }
                else if (types::UserOption::UseSystemBackplaneDataForCurrent ==
                         l_userSelectedOption)
                {
                    l_rc = updateKeywordValue(
                        l_srcVpdPath, l_aRecordKwInfo["sourceRecord"],
                        l_aRecordKwInfo["sourceKeyword"],
                        l_aRecordKwInfo["sourcekeywordValue"]);
                }
                else if (types::UserOption::NewValueOnBoth ==
                         l_userSelectedOption)
                {
                    std::string l_newValue;
                    std::cout
                        << std::endl
                        << "Enter the new value to update on both "
                           "primary & backup. Value should be in ASCII or "
                           "in HEX(prefixed with 0x) : ";
                    std::cin >> l_newValue;
                    std::cout << std::endl
                              << std::string(191, '=') << std::endl;

                    try
                    {
                        const auto& l_binaryVector =
                            utils::convertToBinary(l_newValue);

                        if (!l_binaryVector)
                        {
                            throw std::runtime_error(std::format(
                                "Failed to get value {} in binary vector",
                                l_newValue));
                        }

                        l_rc = updateKeywordValue(
                            l_srcVpdPath, l_aRecordKwInfo["sourceRecord"],
                            l_aRecordKwInfo["sourceKeyword"],
                            l_binaryVector.value());
                    }
                    catch (const std::exception& l_ex)
                    {
                        // TODO: Enable logging when verbose is enabled.
                        std::cerr << l_ex.what() << std::endl;
                    }
                }
                else if (types::UserOption::SkipCurrent == l_userSelectedOption)
                {
                    std::cout << std::endl
                              << "Skipped the above record-keyword pair. "
                                 "Continue to the next available pair."
                              << std::endl;
                }
                else if (types::UserOption::Exit == l_userSelectedOption)
                {
                    std::cout << "Exit successfully" << std::endl;
                    l_exit = true;
                    break;
                }
                else
                {
                    std::cout << "Provide a valid option. Retrying for the "
                                 "current record-keyword pair"
                              << std::endl;
                }
            }
            if (l_exit)
            {
                l_rc = constants::SUCCESS;
                break;
            }
        } while (true);
    }
    catch (const std::exception& l_ex)
    {
        // TODO: Enable logging when verbose is enabled.
        std::cerr << l_ex.what() << std::endl;
    }

    return l_rc;
}

int VpdTool::resetVpdOnDbus()
{
    // ToDo: Limit this function to lab mode only.

    int l_rc = constants::FAILURE;
    try
    {
        std::string l_vpdManagerStopCmd(
            "systemctl stop " + std::string(constants::vpdManagerProcessName));

        std::cout << std::flush;
        if (auto l_rc = std::system(l_vpdManagerStopCmd.c_str()); l_rc != 0)
        {
            std::cerr << "Failed to stop " << constants::vpdManagerProcessName
                      << " service. Return code [" << l_rc << "]. Exiting."
                      << std::endl;
            return l_rc;
        }

        std::string l_vpdServiceIsActiveCmd(
            "systemctl is-active --quiet " +
            std::string(constants::vpdManagerProcessName));

        std::cout << std::flush;
        if (auto l_rc = std::system(l_vpdServiceIsActiveCmd.c_str()); l_rc == 0)
        {
            std::cerr
                << constants::vpdManagerProcessName
                << " service is still active, can't proceed further. Return code ["
                << l_rc << "]. Exiting." << std::endl;
            return l_rc;
        }

        std::error_code l_ec;
        if (std::filesystem::exists(INVENTORY_JSON_SYM_LINK, l_ec) &&
            !std::filesystem::remove(INVENTORY_JSON_SYM_LINK, l_ec))
        {
            std::cerr
                << "Error occurred while removing the system inventory JSON sym link ["
                << INVENTORY_JSON_SYM_LINK << "]." << std::endl;

            if (l_ec)
            {
                std::cerr << "Reason: " << l_ec.message() << std::endl;
            }

            std::string l_vpdManagerStartCmd(
                "systemctl start " +
                std::string(constants::vpdManagerProcessName));

            std::cout << std::flush;
            if (auto l_rc = std::system(l_vpdManagerStartCmd.c_str());
                l_rc != 0)
            {
                std::cerr << "Failed to start "
                          << constants::vpdManagerProcessName
                          << " service. Return code [" << l_rc << "]. Exiting."
                          << std::endl
                          << "Reboot BMC to recover the system." << std::endl;
            }
            return l_rc;
        }

        if (static_cast<std::uintmax_t>(-1) ==
            std::filesystem::remove_all(constants::pimPersistPath, l_ec))
        {
            std::cerr
                << "Error occurred while removing the persisted VPD under path ["
                << constants::pimPersistPath << "]." << std::endl;

            if (l_ec)
            {
                std::cerr << "Reason: " << l_ec.message() << std::endl;
            }

            std::cerr << "Reboot BMC to recover the system." << std::endl;
            return l_rc;
        }

        std::string l_pimServiceRestartCmd(
            "systemctl restart " +
            std::string(constants::inventoryManagerService));

        std::cout << std::flush;
        if (auto l_rc = std::system(l_pimServiceRestartCmd.c_str()); l_rc != 0)
        {
            std::cerr << "Failed to restart "
                      << constants::inventoryManagerService
                      << " service. Return code [" << l_rc << "]. Exiting."
                      << std::endl
                      << "Reboot BMC to recover the system." << std::endl;
            return l_rc;
        }

        std::string l_pimServiceIsActiveCmd(
            "systemctl is-active --quiet " +
            std::string(constants::inventoryManagerService));

        std::cout << std::flush;
        if (auto l_rc = std::system(l_pimServiceIsActiveCmd.c_str()); l_rc != 0)
        {
            std::cerr << constants::inventoryManagerService
                      << " service is not active. Return code [" << l_rc
                      << "]. Exiting." << std::endl
                      << "Reboot BMC to recover the system." << std::endl;
            return l_rc;
        }

        std::string l_vpdManagerStartCmd(
            "systemctl start " + std::string(constants::vpdManagerProcessName));

        std::cout << std::flush;
        if (auto l_rc = std::system(l_vpdManagerStartCmd.c_str()); l_rc != 0)
        {
            std::cerr << "Failed to start " << constants::vpdManagerProcessName
                      << " service. Return code [" << l_rc << "]. Exiting."
                      << std::endl
                      << "Reboot BMC to recover the system." << std::endl;
            return l_rc;
        }

        std::cout << std::flush;
        if (auto l_rc = std::system(l_vpdServiceIsActiveCmd.c_str()); l_rc != 0)
        {
            std::cerr << constants::vpdManagerProcessName
                      << " service is not active. Return code [" << l_rc
                      << "]. Exiting." << std::endl
                      << "Reboot BMC to recover the system." << std::endl;
            return l_rc;
        }

        std::string l_waitVpdParserStartCmd(
            "systemctl restart " +
            std::string(constants::waitVpdParserProcessName));

        std::cout << std::flush;
        if (auto l_rc = std::system(l_waitVpdParserStartCmd.c_str()); l_rc != 0)
        {
            std::cerr << "Failed to start "
                      << constants::waitVpdParserProcessName
                      << " service. Return code [" << l_rc << "]. Exiting."
                      << std::endl
                      << "Reboot BMC to recover the system." << std::endl;
            return l_rc;
        }

        l_rc = constants::SUCCESS;
    }
    catch (const std::exception& l_ex)
    {
        // TODO: Enable logging when verbose is enabled.
        std::cerr << l_ex.what() << std::endl;
    }

    return l_rc;
}

types::BinaryVector VpdTool::getVpdValueInBiosConfigManager(
    const std::string& i_recordName, const std::string& i_keywordName) const
{
    types::BinaryVector l_result;
    const auto l_itrToBiosAttributeKeywordMap =
        m_biosAttributeVpdKeywordMap.find(
            types::IpzType(i_recordName, i_keywordName));

    if (l_itrToBiosAttributeKeywordMap != m_biosAttributeVpdKeywordMap.end())
    {
        const auto& l_biosAttributeList =
            l_itrToBiosAttributeKeywordMap->second;
        for (const auto& l_biosAttributeEntry : l_biosAttributeList)
        {
            // get the attribute name
            const std::string l_attributeName =
                std::get<0>(l_biosAttributeEntry);

            // get the number of bits used to store the value in VPD
            const size_t l_numBitsKeyword = std::get<1>(l_biosAttributeEntry);

            auto l_attrValueVariant =
                utils::biosGetAttributeMethodCall(l_attributeName);

            if (auto l_attrVal = std::get_if<int64_t>(&l_attrValueVariant))
            {
                // multiple bytes update

                size_t l_numBytesKeyword =
                    l_numBitsKeyword / constants::VALUE_8;

                // convert to VPD format
                l_result = utils::convertIntegralTypeToBytes(*l_attrVal,
                                                             l_numBytesKeyword);
            }
            else if (auto l_attrVal =
                         std::get_if<std::string>(&l_attrValueVariant))
            {
                utils::toLower(*l_attrVal);

                // Since we are doing mfgClean, we do not
                // care about reading the current VPD keyword value before
                // writing to it.
                if (l_numBitsKeyword == constants::VALUE_1)
                {
                    // single bit update.

                    // get the bit position
                    const uint8_t l_bitPosition =
                        std::get<2>(l_biosAttributeEntry).has_value()
                            ? std::get<2>(l_biosAttributeEntry).value()
                            : constants::VALUE_0;

                    l_result.resize(constants::VALUE_1, constants::VALUE_0);

                    if (l_attrVal->compare("enabled") ==
                        constants::STR_CMP_SUCCESS)
                    {
                        l_result.at(constants::VALUE_0) |=
                            (constants::VALUE_1 << l_bitPosition);
                    }
                    else
                    {
                        l_result.at(constants::VALUE_0) &=
                            ~(constants::VALUE_1 << l_bitPosition);
                    }
                }
                else
                {
                    // single byte update
                    const auto l_enabledValue =
                        std::get<3>(l_biosAttributeEntry).has_value()
                            ? std::get<3>(l_biosAttributeEntry).value()
                            : constants::VALUE_1;

                    const auto l_disabledValue =
                        std::get<4>(l_biosAttributeEntry).has_value()
                            ? std::get<4>(l_biosAttributeEntry).value()
                            : constants::VALUE_0;

                    l_result.emplace_back((l_attrVal->compare("enabled") ==
                                           constants::STR_CMP_SUCCESS)
                                              ? l_enabledValue
                                              : l_disabledValue);
                }
            }
            else
            {
                std::cerr << "Invalid value received for attribute [" +
                                 l_attributeName + "] from BIOS Config Manager";
            }
        } // BIOS attribute loop end
    }
    return l_result;
}

void VpdTool::clearVpdDumpDir() const noexcept
{
    try
    {
        if (std::filesystem::exists(constants::badVpdPath))
        {
            std::filesystem::remove_all(constants::badVpdPath);
        }
    }
    catch (const std::exception& l_ex)
    {
        std::cerr << "Failed to clear VPD dump path:[" +
                         std::string(constants::badVpdPath) + "]. Error: "
                  << l_ex.what() << std::endl;
    }
}

int VpdTool::validateRedundantEeprom(
    const std::string& i_fruPath) const noexcept
{
    if (i_fruPath.empty())
    {
        std::println(stderr, "Failed to validate EEPROM: Empty EEPROM path.");
        return static_cast<int>(ErrorCode::INVALID_INPUT_PARAMETER);
    }

    int l_rc = constants::FAILURE;
    std::string l_errMsg;

    try
    {
        if (utils::validateRedundantEeprom(i_fruPath))
        {
            std::println(
                "Validation successful: Given EEPROM [{}] and its redundant EEPROM have matching VPD.",
                i_fruPath);
            l_rc = constants::SUCCESS;
        }
        else
        {
            std::println(
                stderr,
                "Validation failed: Given EEPROM [{}] and its redundant EEPROM have mismatched VPD. "
                "Check system logs for detailed mismatch information.",
                i_fruPath);
        }
    }

    catch (const sdbusplus::exception::SdBusError& l_ex)
    {
        const std::string l_errName = l_ex.name() ? l_ex.name() : "";

        if (l_errName == constants::InvalidArgument)
        {
            l_rc = static_cast<int>(ErrorCode::INVALID_INPUT_PARAMETER);
        }
        else
        {
            l_rc = static_cast<int>(ErrorCode::DBUS_CALL_FAILED);
        }
        l_errMsg = l_ex.what();
    }
    catch (const std::exception& l_ex)
    {
        l_rc = static_cast<int>(ErrorCode::STANDARD_EXCEPTION);
        l_errMsg = l_ex.what();
    }

    if (!l_errMsg.empty())
    {
        std::println(
            stderr,
            "Failed to validate EEPROM [{}] against its redundant EEPROM. Error: {} See journal logs for more information.",
            i_fruPath, l_errMsg);
    }
    return l_rc;
}

} // namespace vpd
