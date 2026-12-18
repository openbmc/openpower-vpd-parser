#pragma once

#include "config_manager.hpp"
#include "types.hpp"
#include "worker.hpp"

#include <sdbusplus/asio/object_server.hpp>

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <queue>

namespace vpd
{

/**
 * @brief class to orchestrate chassis-based VPD collection and threadpool
 * lifecycle tracking
 *
 * This class acts as a central mediator between the Manager and Worker layers,
 * It encapsulates the entire threading domain,ensuring that both the Manager
 * and Worker classes remain entirely agnostic of thread execution and
 * synchronization details.
 *
 * Its primary responsibilities include:
 * - **Concurrency Abstraction**: Starting and Managing chassis-specific thread
 * pools and task scheduling for VPD collection.
 * - **State Management**: Implementing skip logic for redundant requests,
 * completion tracking, and failure handling.
 * - **Asynchronous Communication**: Monitoring background tasks and
 * publishing VPD collection status (In Progress, Failed, Completed) to D-Bus.
 *
 * By strictly isolating the threading logic here, the architecture
 * achieves loose coupling, allowing the classes on data processing
 * without awareness of the underlying execution model.
 */

class ThreadManager
{
  public:
    /**
     * @brief ThreadManager Constructor
     *
     * @param[in] configManager - Shared pointer to the configmanager class
     * @param[in] progressInterface - Shared pointer to the D-Bus progress
     * interface for updating VPD collection status
     */
    ThreadManager(const std::shared_ptr<ConfigManager>& configManager,
                  const std::shared_ptr<sdbusplus::asio::dbus_interface>&
                      progressInterface);

    // deleted methods
    ThreadManager(const ThreadManager&) = delete;
    ThreadManager& operator=(const ThreadManager&) = delete;
    ThreadManager(ThreadManager&&) = delete;
    ThreadManager& operator=(ThreadManager&&) = delete;

    /**
     * @brief Destructor
     */
    ~ThreadManager() = default;

    /**
     * @brief Trigger multi-threaded VPD collection for all FRUs
     *
     * This API spawns threads to collect VPD for all FRUs in the system
     * in parallel. It orchestrates the collection process across all chassis
     * and their respective FRUs.
     */
    void collectAllFruVpd();

    /**
     * @brief Trigger multi-threaded VPD collection for FRUs of a specific chassis
     *
     * This API first collects the VPD of the chassis motherboard EEPROM. Only
     * if the motherboard EEPROM is present and its VPD collection succeeds,
     * it spawns threads to collect VPD for all other FRUs belonging to the
     * provided chassis in parallel.
     *
     * @param[in] chassisEepromPath - Motherboard EEPROM path of the chassis.
     * @param[in] chassisJson - Chassis-specific JSON configuration containing
     *                          the FRU list.
     *
     * @return true if the collection was successfully initiated, false
     * otherwise. This does not indicate the VPD collection status of the
     * chassis or its FRUs.
     */
    bool collectAllFruVpdByChassis(const std::string& chassisEepromPath,
                                   const nlohmann::json& chassisJson) noexcept;

  private:
    /**
     * @brief Context structure for FRU collection thread pool
     *
     * Encapsulates shared state for parallel FRU VPD collection threads.
     * Multiple threads share a single instance to coordinate work distribution
     * via a shared iterator over the FRU list.
     */
    struct FruThreadContext
    {
        /**
         * @brief Constructor
         * @param[in] chassisEepromPath - Chassis EEPROM path
         * @param[in] chassisJson - Chassis JSON containing FRU list
         *
         * @throw nlohmann json exception
         */
        explicit FruThreadContext(const std::string& chassisEepromPath,
                                  const nlohmann::json& chassisJson) :
            chassisEepromPath(chassisEepromPath), chassisJson(chassisJson),
            frus(this->chassisJson["frus"]
                     .get_ref<const nlohmann::json::object_t&>()),
            fruItr(frus.begin())
        {}

        const std::string chassisEepromPath;  // Chassis EEPROM
        const nlohmann::json chassisJson;     // Chassis configuration
        const nlohmann::json::object_t& frus; // FRU list reference
        nlohmann::json::object_t::const_iterator fruItr; // Shared iterator
        std::mutex fruItrMutex;                          // Iterator protection
    };

#ifdef IBM_SYSTEM
    /**
     * @brief Handle chassis having system VPD for FRUs collection.
     *
     * The API reads the Present property from D-Bus, calls updateSystemView,
     * and pushes the result onto chassisResultQueue to notify the completion
     * handler, as VPD for the chassis having system VPD is collected already.
     *
     * In case of any error, chassis count will be decremented and the
     * waiting thread is notified.
     *
     * @param[in] chassisJson - Chassis JSON containing FRU configuration.
     * @param[in] chassisId   - Chassis ID.
     * @param[in] eepromPath  - EEPROM file path for the chassis containing
     * VPD.
     */
    void handleChassisHavingSystemVpd(const nlohmann::json& chassisJson,
                                      const std::string& chassisId,
                                      const std::string& eepromPath) noexcept;
#endif

    // Shared pointer to ConfigManager object
    const std::shared_ptr<ConfigManager>& configManager{nullptr};

    // Shared pointer to progress interface for D-Bus status updates
    const std::shared_ptr<sdbusplus::asio::dbus_interface>& progressInterface{
        nullptr};

    // Shared pointer to Logger object
    std::shared_ptr<Logger> logger{nullptr};

    // Map of ChassisID to {Inventory path, Chassis presence}
    types::ChassisStateMap chassisStateMap;

    // Mutex to guard critical resource
    std::mutex mutex;

    // Tracks chassis VPD collection results awaiting processing
    std::queue<types::ChassisCollectionResult> chassisResultQueue;

    // Chassis VPD collection result, whose action based on the result is
    // pending
    std::atomic<size_t> chassisCount{0};

    // Number of FRUs pending VPD collection
    std::atomic<size_t> frusCount{0};

    // Condition variable to signal chassis and FRU VPD completion
    std::condition_variable completionCv;

    /**
     * @brief Trigger multi-threaded VPD collection of all chassis's motherboard
     *
     * This API spawns thread for each chassis motherboard
     * to collect VPD in parallel. Each thread receives:
     * - EEPROM path of the motherboard
     * - Chassis-specific JSON configuration
     * The method uses the Worker API to perform actual VPD collection for
     * each motherboard EEPROM.
     *
     */
    void collectAllChassisVpd();

    /**
     * @brief Updates the system view with the given chassis information.
     *
     * Retrieves the inventory object path from the chassis JSON and stores
     * the chassis state information in the system view map.
     *
     * The stored information includes:
     * - Inventory object path
     * - Presence status of the chassis
     *
     * Thread-safe access to the chassis state map is ensured using a mutex.
     *
     * @param[in] chassisId - Unique identifier of the chassis.
     * @param[in] eepromPath - EEPROM path associated with the chassis.
     * @param[in] isPresent - Indicates whether the chassis is present.
     */
    void updateSystemView(const std::string& chassisId,
                          const std::string& eepromPath,
                          const bool isPresent) noexcept;

    /**
     * @brief Updates overall VPD collection status on D-Bus progress interface
     *
     * This API updates the Status property on the D-Bus progress interface
     * and signals the property change. It encapsulates the D-Bus property
     * update logic for overall VPD collection status.
     *
     * @param[in] status - VPD collection status enum value
     */
    void updateOverallCollectionStatus(
        const types::VpdCollectionStatus status) const noexcept;

    /**
     * @brief Process collected chassis VPD results asynchronously.
     *
     * This API processes motherboard/chassis VPD collection results pushed into
     * the chassis task queue. For every collected chassis:
     *
     * 1. Pop chassis result from the queue.
     * 2. Verify chassis presence state.
     * 3. Launch FRU VPD collection thread pool for the chassis.
     * 4. Update FRU and chassis collection counters.
     *
     * Processing continues until all chassis and FRU VPD collection is
     * complete, or until VPD_COLLECTION_TIMEOUT_SEC seconds have elapsed.
     * On timeout an async PEL is created.
     *
     * @return true if all chassis and FRU VPD collection completed
     *         successfully within the timeout window, otherwise returns false.
     */
    bool processChassisResults() noexcept;

    /**
     * @brief Launch FRU VPD collection threads for a chassis.
     *
     * Creates a thread pool for the provided chassis and initiates
     * parallel VPD collection for all FRUs belonging to that chassis.
     *
     * @param[in] chassisEepromPath - EEPROM path of the chassis where its
     * VPD is present.
     * @param[in] chassisJson - Chassis based JSON object.
     * @param[in] maxThreadsPerChassis - Maximum threads allowed for
     * collecting FRUs VPD per chassis.
     */
    void launchFruCollectionPool(const std::string& chassisEepromPath,
                                 const nlohmann::json& chassisJson,
                                 const size_t maxThreadsPerChassis) noexcept;

    /**
     * @brief Process FRU VPD collection tasks from shared thread context
     *
     * Continuously retrieves the next available FRU from the shared
     * FruThreadContext and performs VPD collection for that FRU. Work is
     * distributed across multiple worker threads using a shared, thread-safe
     * iterator. Processing continues until no unprocessed FRUs remain in the
     * context.
     *
     * After each FRU is processed, the pending FRU count is updated and the
     * waiting thread is notified.
     *
     * @note The chassis EEPROM path is excluded from FRU VPD collection.
     *
     * @param[in] fruThreadContext - Shared context containing FRU
     * configuration and work-distribution state.
     */
    void processFruCollection(
        const std::shared_ptr<FruThreadContext>& fruThreadContext,
        const bool isOverallCollection = true) noexcept;

    /**
     * @brief Get next FRU path from shared context
     *
     * Retrieves and advances the shared FRU iterator from the FruThreadContext
     * object in a thread-safe manner. The chassis EEPROM path is skipped and
     * not returned by this function. Multiple FRU collection threads use this
     * API to coordinate work distribution.
     *
     * @param[in] fruThreadContext - Shared FRU thread context.
     *
     * @return The next FRU path to process, or an empty string if no more
     *         FRU paths are available.
     */
    std::string getNextFruPath(const std::shared_ptr<FruThreadContext>&
                                   fruThreadContext) const noexcept;
};

} // namespace vpd
