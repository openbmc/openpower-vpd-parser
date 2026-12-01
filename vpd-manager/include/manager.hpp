#pragma once

#include "backup_restore.hpp"
#include "config_manager.hpp"
#include "constants.hpp"
#include "gpio_monitor.hpp"
#include "logger.hpp"
#include "thread_manager.hpp"
#include "types.hpp"
#include "worker.hpp"

#include <oem-handler/ibm_handler.hpp>
#include <sdbusplus/asio/object_server.hpp>

namespace vpd
{
/**
 * @brief Class to manage VPD processing.
 *
 * The class is responsible to implement methods to manage VPD on the system.
 * It also implements methods to be exposed over D-Bus required to access/edit
 * VPD data.
 */
class Manager
{
  public:
    /**
     * List of deleted methods.
     */
    Manager(const Manager&) = delete;
    Manager& operator=(const Manager&) = delete;
    Manager(Manager&&) = delete;

    /**
     * @brief Constructor.
     *
     * @param[in] ioCon - IO context.
     * @param[in] iFace - interface to implement.
     * @param[in] progressiFace - Interface to track collection progress.
     * @param[in] connection - Dbus Connection.
     */
    Manager(
        const std::shared_ptr<boost::asio::io_context>& ioCon,
        const std::shared_ptr<sdbusplus::asio::dbus_interface>& iFace,
        const std::shared_ptr<sdbusplus::asio::dbus_interface>& progressiFace,
        const std::shared_ptr<sdbusplus::asio::connection>& asioConnection);

    /**
     * @brief Destructor.
     */
    ~Manager() = default;

    /**
     * @brief Update keyword value.
     *
     * This API is used to update keyword value on the given input path and its
     * redundant path(s) if any taken from system config JSON.
     *
     * To update IPZ type VPD, input parameter for writing should be in the form
     * of (Record, Keyword, Value). Eg: ("VINI", "SN", {0x01, 0x02, 0x03}).
     *
     * To update Keyword type VPD, input parameter for writing should be in the
     * form of (Keyword, Value). Eg: ("PE", {0x01, 0x02, 0x03}).
     *
     * @param[in] i_vpdPath - Path (inventory object path/FRU EEPROM path).
     * @param[in] i_paramsToWriteData - Input details.
     *
     * @return On success returns number of bytes written, on failure returns
     * -1.
     */
    int updateKeyword(const types::Path i_vpdPath,
                      const types::WriteVpdParams i_paramsToWriteData);

    /**
     * @brief Update keyword value on hardware.
     *
     * This API is used to update keyword value on hardware. Updates only on the
     * given input hardware path, does not look for corresponding redundant or
     * primary path against the given path. To update corresponding paths, make
     * separate call with respective path.
     *
     * To update IPZ type VPD, input parameter for writing should be in the form
     * of (Record, Keyword, Value). Eg: ("VINI", "SN", {0x01, 0x02, 0x03}).
     *
     * To update Keyword type VPD, input parameter for writing should be in the
     * form of (Keyword, Value). Eg: ("PE", {0x01, 0x02, 0x03}).
     *
     * @param[in] i_fruPath - EEPROM path of the FRU.
     * @param[in] i_paramsToWriteData - Input details.
     *
     * @return On success returns number of bytes written, on failure returns
     * -1.
     *
     * @throw xyz.openbmc_project.Common.Error.InvalidArgument
     */
    int updateKeywordOnHardware(
        const types::Path i_fruPath,
        const types::WriteVpdParams i_paramsToWriteData);

    /**
     * @brief Read keyword value.
     *
     * API can be used to read VPD keyword from the given input path.
     *
     * To read keyword of type IPZ, input parameter for reading should be in the
     * form of (Record, Keyword). Eg: ("VINI", "SN").
     *
     * To read keyword from keyword type VPD, just keyword name has to be
     * supplied in the input parameter. Eg: ("SN").
     *
     * @param[in] i_fruPath - EEPROM path.
     * @param[in] i_paramsToReadData - Input details.
     *
     * @throw
     * - sdbusplus::xyz::openbmc_project::Common::Device::Error::ReadFailure.
     * - sdbusplus::xyz::openbmc_project::Common::Error::InvalidArgument.
     *
     * @return On success returns the read value in variant of array of bytes.
     * On failure throws exception.
     */
    types::DbusVariantType readKeyword(
        const types::Path i_fruPath,
        const types::ReadVpdParams i_paramsToReadData);

    /**
     * @brief Collect single FRU VPD
     * API can be used to perform VPD collection for the given FRU, only if the
     * current state of the system matches with the state at which the FRU is
     * allowed for VPD recollection.
     *
     * @param[in] i_dbusObjPath - D-bus object path
     * @param[in] i_isCMFlow - Flag which indicates whether this API is being
     * invoked during concurrent maintenance flow. Default value is considered
     * as true.
     *
     * @throw sdbusplus::xyz::openbmc_project::Common::Error::InvalidArgument
     * @throw sdbusplus::xyz::openbmc_project::Common::Error::NotAllowed
     * @throw sdbusplus::xyz::openbmc_project::Common::Error::ResourceNotFound
     */
    void collectSingleFruVpd(const sdbusplus::object_path& i_dbusObjPath,
                             const bool i_isCMFlow = true);

    /**
     * @brief Delete single FRU VPD
     * API can be used to perform VPD deletion for the given FRU.
     *
     * @param[in] i_dbusObjPath - D-bus object path
     * @param[in] i_isCMFlow - Flag which indicates whether this API is being
     * invoked during concurrent maintenance flow. Default value is considered
     * as true.
     *
     * @throw sdbusplus::xyz::openbmc_project::Common::Error::InvalidArgument
     * @throw sdbusplus::xyz::openbmc_project::Common::Error::NotAllowed
     */
    void deleteSingleFruVpd(const sdbusplus::object_path& i_dbusObjPath,
                            const bool i_isCMFlow = true);

    /**
     * @brief Get expanded location code.
     *
     * API to get expanded location code from the unexpanded location code.
     *
     * @param[in] i_unexpandedLocationCode - Unexpanded location code.
     * @param[in] i_nodeNumber - Denotes the node in case of a multi-node
     * configuration, defaulted to zero in case of single node system.
     *
     * @throw xyz.openbmc_project.Common.Error.InvalidArgument for
     * invalid argument.
     *
     * @return Location code of the FRU.
     *
     * @note We currently support a maximum of 12 nodes because the patch
     * panel supports a maximum of 12 sleds.
     */
    std::string getExpandedLocationCode(
        const std::string& i_unexpandedLocationCode,
        const uint16_t i_nodeNumber = 0);

    /**
     * @brief Get D-Bus object path of FRUs from expanded location code.
     *
     * An API to get list of FRU D-Bus object paths for a given expanded
     * location code.
     *
     * @param[in] i_expandedLocationCode - Expanded location code.
     *
     * @throw xyz.openbmc_project.Common.Error.InvalidArgument for
     * invalid argument.
     *
     * @return List of FRUs D-Bus object paths for the given location code.
     */
    types::ListOfPaths getFrusByExpandedLocationCode(
        const std::string& i_expandedLocationCode);

    /**
     * @brief Get D-Bus object path of FRUs from unexpanded location code.
     *
     * An API to get list of FRU D-Bus object paths for a given unexpanded
     * location code.
     *
     * @param[in] i_unexpandedLocationCode - Unexpanded location code.
     * @param[in] i_nodeNumber - Denotes the node in case of a multi-node
     * configuration, defaulted to zero in case of single node system.
     *
     * @throw xyz.openbmc_project.Common.Error.InvalidArgument for
     * invalid argument.
     *
     * @return List of FRUs D-Bus object paths for the given location code.
     */
    types::ListOfPaths getFrusByUnexpandedLocationCode(
        const std::string& i_unexpandedLocationCode,
        const uint16_t i_nodeNumber = 0);

    /**
     * @brief Get Hardware path
     * API can be used to get EEPROM path for the given inventory path.
     *
     * @param[in] i_dbusObjPath - D-bus object path
     *
     * @throw
     *  - sdbusplus::xyz::openbmc_project::Common::Error::InvalidArgument
     *  - sdbusplus::xyz::openbmc_project::Common::Error::InternalFailure
     *  - com.ibm.VPD.Error.PathNotFound
     *
     * @return An array containing hardware paths corresponding to given D-Bus
     * object path, if the path fully or partially inherits data from the
     * corresponding EEPROM. The first entry represents the primary hardware
     * path. All other entries(if any) represents the redundant
     * hardware paths. Note: The inventory path must be present in the
     * system configuration JSON used by vpd-manager.
     *
     */
    types::EepromPathList getHwPath(
        const sdbusplus::object_path& i_dbusObjPath);

    /**
     * @brief  Perform VPD recollection
     * This api will trigger parser to perform VPD recollection for FRUs that
     * can be replaced at standby.
     */
    void performVpdRecollection();

    /**
     * @brief Get unexpanded location code.
     *
     * An API to get unexpanded location code and node number from expanded
     * location code.
     *
     * @param[in] i_expandedLocationCode - Expanded location code.
     *
     * @throw xyz.openbmc_project.Common.Error.InvalidArgument for
     * invalid argument.
     *
     * @return Location code in unexpanded format and its node number.
     */
    std::tuple<std::string, uint16_t> getUnexpandedLocationCode(
        const std::string& i_expandedLocationCode);

    /**
     * @brief API to collect all FRUs VPD.
     *
     * This api will call OEM handler API to perform VPD collection for all FRUs
     * present in the system config JSON.
     *
     * Note:
     * System VPD collection will always be skipped.
     * If host is in power on state, FRUs marked as 'powerOffOnly' in the
     * system config JSON will be skipped.
     *
     * @return true on successful request made, false otherwise.
     */
    bool collectAllFruVpd() const noexcept;

    /**
     * @brief API to collect VPD for all FRUs of a single chassis.
     *
     * This API triggers VPD collection for all FRUs belonging to the chassis
     * identified by the given chassis ID.
     *
     * @note The request is rejected if VPD collection is currently in progress.
     * @note Collection is rejected if the requested chassis is configured
     *       to contain system VPD.
     *
     * @param[in] i_chassisId - Chassis ID whose FRUs' VPD needs to be
     *                          collected. Provide 0 for single-chassis systems
     *                          where no chassis ID is assigned.
     *
     * @throw xyz.openbmc_project.Common.Error.NotAllowed if VPD collection
     *        is currently in progress or the chassis belongs to system VPD.
     * @throw xyz.openbmc_project.Common.Error.InvalidArgument if the chassis
     *        ID does not map to any chassis in the system config JSON.
     *
     * @return true if collection was successfully initiated, false otherwise.
     */
    bool collectAllFruVpdByChassis(const size_t i_chassisId);

    /**
     * @brief API to delete all FRU VPD.
     *
     * This API deletes all FRU VPD other than system VPD from PIM persisted
     * path and restarts PIM service.
     */
    void deleteAllFRUVPD() const noexcept;

    /**
     * @brief Get parsed VPD for a given FRU EEPROM path.
     *
     * @param[in] i_fruPath - FRU EEPROM path.
     *
     * @throw xyz.openbmc_project.Common.Error.InvalidArgument
     * @throw xyz.openbmc_project.Common.Device.Error.ReadFailure
     *
     * @return Parsed VPD as ParsedVpdMap variant.
     */
    types::ParsedVpdMap getParsedVpd(const types::Path& i_fruPath);

    /**
     * @brief Checks whether the primary EEPROM's VPD matches that of its
     * redundant EEPROM.
     *
     * This API checks whether the given primary EEPROM and its corresponding
     * redundant EEPROM (as defined in the system configuration JSON) contain
     * the same VPD.
     *
     * Note:
     * - If there is no corresponding redundant EEPROM path, or
     * - If the given EEPROM path is not part of the system configuration JSON,
     *   the API throws an InvalidArgument error.
     * - If any VPD mismatches are found, the details are recorded in an
     *   informational PEL.
     *
     * @return true if the VPD on given EEPROM and its redundant EEPROM are the
     * same; false otherwise.
     *
     * @throws xyz.openbmc_project.Common.Error.InvalidArgument
     *         If the given EEPROM does not have a corresponding
     *         redundant EEPROM path defined in the system configuration JSON.
     */
    bool validateRedundantEeprom(const types::Path& i_fruPath) const;

  private:
    /**
     * @brief An api to check validity of unexpanded location code.
     *
     * @param[in] i_locationCode - Unexpanded location code.
     *
     * @return True/False based on validity check.
     */
    bool isValidUnexpandedLocationCode(const std::string& i_locationCode);

    /**
     * @brief API to read VPD collection mode.
     *
     * Collection mode denotes if the VPD needs to be read from file or actual
     * hardware.
     */
    void readVpdCollectionMode() noexcept;

    // Shared pointer to Listener object.
    std::shared_ptr<Listener> m_eventListener;

    // Shared pointer to asio context object.
    const std::shared_ptr<boost::asio::io_context>& m_ioContext;

    // Shared pointer to Dbus interface class.
    const std::shared_ptr<sdbusplus::asio::dbus_interface>& m_interface;

    // Shared pointer to collection progress interface class.
    const std::shared_ptr<sdbusplus::asio::dbus_interface>& m_progressInterface;

    // Shared pointer to bus connection.
    const std::shared_ptr<sdbusplus::asio::connection>& m_asioConnection;

    // Shared pointer to GpioMonitor class
    std::shared_ptr<GpioMonitor> m_gpioMonitor;

    // Variable to hold current collection status
    std::string m_vpdCollectionStatus{constants::vpdCollectionNotStarted};

    // Shared pointer to backup and restore class
    std::shared_ptr<BackupAndRestore> m_backupAndRestoreObj;

    // Shared pointer to oem specific class.
    std::shared_ptr<IbmHandler> m_ibmHandler;

    // VPD collection mode. Default is hardware mode.
    types::VpdCollectionMode m_vpdCollectionMode =
        types::VpdCollectionMode::DEFAULT_MODE;

    // Shared pointer to logger class.
    std::shared_ptr<Logger> m_logger;

    // unique pointer to Thread Manager object
    std::unique_ptr<ThreadManager> m_threadManager{nullptr};

    // shared pointer to Config Manager object
    std::shared_ptr<ConfigManager> m_configManager{nullptr};
};

} // namespace vpd
