#include "gateway/device/device_driver.hpp"

namespace gateway {

Rs485DeviceDriver::Rs485DeviceDriver(
    const std::string& deviceId, 
    std::shared_ptr<ModbusRtuDriver> modbusDriver)
    : deviceId_(deviceId)
    , modbusDriver_(modbusDriver)
{
}

DeviceDriverStatus Rs485DeviceDriver::status() const {
    std::lock_guard<std::mutex> lock(statusMutex_);
    return status_;
}

void Rs485DeviceDriver::updateCommunicationSuccess() {
    std::lock_guard<std::mutex> lock(statusMutex_);
    status_.isOnline = true;
    status_.lastCommunication = std::chrono::system_clock::now();
    status_.lastError.clear();
}

void Rs485DeviceDriver::updateCommunicationError(const std::string& error) {
    std::lock_guard<std::mutex> lock(statusMutex_);
    status_.errorCount++;
    status_.lastError = error;
    
    // 连续多次错误后标记为离线
    if (status_.errorCount >= 3) {
        status_.isOnline = false;
    }
}

} // namespace gateway
