#include "core/device_manager/DeviceManager.hpp"

// clang-format off
#ifdef _WIN32
#include <windows.h>
#include <setupapi.h>
#else
#include <fcntl.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#include <cerrno>
#include <filesystem>
#include <fstream>
#endif
// clang-format on

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "core/device_manager/DeviceSubscriber.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/InjectorStm32WbSerialLink.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "utils/ErrorCode.hpp"
#include "utils/SerDes.hpp"

namespace stfuzz {
namespace core {
namespace device_manager {

namespace {

#ifdef _WIN32
constexpr DWORD kReadTotalTimeoutMs = 1000;
constexpr DWORD kWriteTimeoutMs = 1000;
constexpr DWORD kDriverBufferSize = 4096;
#endif
constexpr std::size_t kReadChunkSize = 1024;

/** @brief Reads the decimal `baud_rate` entry of @p config. */
utils::ErrorCode ResolveBaudRate(const DeviceManager::ConfigMap& config,
                                 uint32_t* baud_rate) {
  if (baud_rate == nullptr) {
    return utils::ErrorCode::kInvalidArgument;
  }

  std::string baud_str;
  const utils::ErrorCode status =
      utils::SerDes::Serialize(baud_str, config, "baud_rate");
  if (!utils::IsOk(status)) {
    return status;
  }

  uint32_t parsed = 0;
  const char* last = baud_str.data() + baud_str.size();
  const auto res = std::from_chars(baud_str.data(), last, parsed, 10);
  if (res.ec != std::errc() || res.ptr != last || parsed == 0) {
    return utils::ErrorCode::kInvalidBaudRate;
  }

  *baud_rate = parsed;
  return utils::ErrorCode::kOk;
}

/** @brief Reads the hexadecimal `vendor_id` entry of @p config. */
utils::ErrorCode ResolveVendorId(const DeviceManager::ConfigMap& config,
                                 uint16_t* vendor_id) {
  if (vendor_id == nullptr) {
    return utils::ErrorCode::kInvalidArgument;
  }

  std::string vendor_str;
  const utils::ErrorCode status =
      utils::SerDes::Serialize(vendor_str, config, "vendor_id");
  if (!utils::IsOk(status)) {
    return status;
  }

  // Accept an optional 0x prefix. from_chars does not parse it.
  std::string_view view = vendor_str;
  if (view.rfind("0x", 0) == 0 || view.rfind("0X", 0) == 0) {
    view.remove_prefix(2);
  }
  if (view.empty()) {
    return utils::ErrorCode::kInvalidArgument;
  }

  const std::string hex_str(view);
  const char* const hex_begin = hex_str.data();
  const char* const hex_end = hex_begin + hex_str.size();
  uint32_t raw_value = 0;
  const auto res = std::from_chars(hex_begin, hex_end, raw_value, 16);
  if (res.ec != std::errc() || res.ptr != hex_end || raw_value == 0 ||
      raw_value > 0xFFFFU) {
    return utils::ErrorCode::kInvalidArgument;
  }

  *vendor_id = static_cast<uint16_t>(raw_value);
  return utils::ErrorCode::kOk;
}

#ifdef _WIN32
/** @brief Extracts the vendor ID from a hardware ID such as `USB\VID_0483&...`.
 */
utils::ErrorCode ParseVendorId(uint16_t* vendor_id,
                               const std::string& hardware_id) {
  const std::size_t position = hardware_id.find("VID_");
  if (vendor_id == nullptr || position == std::string::npos ||
      hardware_id.size() < position + 8) {
    return utils::ErrorCode::kInvalidArgument;
  }

  const std::string digits = hardware_id.substr(position + 4, 4);
  const char* const digits_begin = digits.data();
  const char* const digits_end = digits_begin + digits.size();
  const auto result = std::from_chars(digits_begin, digits_end, *vendor_id, 16);
  if (result.ec != std::errc() || result.ptr != digits_end) {
    return utils::ErrorCode::kInvalidArgument;
  }
  return utils::ErrorCode::kOk;
}

/** @brief Reads a string registry property of a device. Empty on failure. */
std::string GetDeviceProperty(HDEVINFO device_info,
                              SP_DEVINFO_DATA* device_data, DWORD property) {
  std::array<char, 256> buffer{};
  if (SetupDiGetDeviceRegistryPropertyA(
          device_info, device_data, property, nullptr,
          reinterpret_cast<PBYTE>(buffer.data()),
          static_cast<DWORD>(buffer.size() - 1), nullptr) == 0) {
    return {};
  }
  return {buffer.data()};
}

/** @brief Removes the trailing ` (COMx)` that Windows adds to friendly names.
 */
std::string StripPortSuffix(std::string name) {
  const std::size_t pos = name.rfind(" (COM");
  if (pos != std::string::npos && !name.empty() && name.back() == ')') {
    name.erase(pos);
  }
  return name;
}

/** @brief Reads the port name (e.g. `COM3`) of a device. Empty on failure. */
std::string GetPortName(HDEVINFO device_info, SP_DEVINFO_DATA* device_data) {
  const HKEY key = SetupDiOpenDevRegKey(
      device_info, device_data, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
  if (key == INVALID_HANDLE_VALUE) {
    return {};
  }

  std::array<char, 256> name{};
  auto size = static_cast<DWORD>(name.size() - 1);
  DWORD type = 0;
  const LONG result =
      RegQueryValueExA(key, "PortName", nullptr, &type,
                       reinterpret_cast<LPBYTE>(name.data()), &size);
  RegCloseKey(key);
  if (result != ERROR_SUCCESS || type != REG_SZ) {
    return {};
  }
  return {name.data()};
}

/** @brief Lists the present COM ports, marking those matching the vendor ID. */
utils::ErrorCode ListSerialPorts(std::vector<DeviceState>* devices,
                                 uint16_t expected_vendor_id) {
  GUID ports_guid{};
  DWORD guid_count = 0;
  if (SetupDiClassGuidsFromNameA("Ports", &ports_guid, 1, &guid_count) == 0 ||
      guid_count == 0) {
    return utils::ErrorCode::kPortScanFailed;
  }

  const HDEVINFO device_info =
      SetupDiGetClassDevsA(&ports_guid, nullptr, nullptr, DIGCF_PRESENT);
  if (device_info == INVALID_HANDLE_VALUE) {
    return utils::ErrorCode::kPortScanFailed;
  }

  SP_DEVINFO_DATA device_data{};
  device_data.cbSize = sizeof(device_data);
  for (DWORD index = 0;
       SetupDiEnumDeviceInfo(device_info, index, &device_data) != 0; ++index) {
    DeviceState device;
    device.port_name = GetPortName(device_info, &device_data);
    // Skip parallel ports and other non-COM entries of the Ports class.
    if (device.port_name.rfind("COM", 0) != 0) {
      continue;
    }

    device.device_name =
        GetDeviceProperty(device_info, &device_data, SPDRP_FRIENDLYNAME);
    if (device.device_name.empty()) {
      device.device_name =
          GetDeviceProperty(device_info, &device_data, SPDRP_DEVICEDESC);
    }
    device.device_name = StripPortSuffix(device.device_name);
    if (device.device_name.empty()) {
      device.device_name = device.port_name;
    }

    uint16_t vendor_id = 0;
    const std::string hardware_id =
        GetDeviceProperty(device_info, &device_data, SPDRP_HARDWAREID);
    device.supported = utils::IsOk(ParseVendorId(&vendor_id, hardware_id)) &&
                       vendor_id == expected_vendor_id;
    device.connection_state = ConnectionState::kConnected;
    devices->push_back(device);
  }

  SetupDiDestroyDeviceInfoList(device_info);
  return utils::ErrorCode::kOk;
}

/** @brief Sets 8N1, no flow control, the baud rate and timeouts on a port. */
utils::ErrorCode ConfigurePort(void* handle_ptr, uint32_t baud_rate) {
  auto* const handle = static_cast<HANDLE>(handle_ptr);
  DCB dcb{};
  dcb.DCBlength = sizeof(dcb);
  if (GetCommState(handle, &dcb) == 0) {
    return utils::ErrorCode::kPortConfigFailed;
  }
  dcb.BaudRate = baud_rate;
  dcb.ByteSize = 8;
  dcb.Parity = NOPARITY;
  dcb.StopBits = ONESTOPBIT;
  dcb.fBinary = TRUE;
  dcb.fParity = FALSE;
  dcb.fOutxCtsFlow = FALSE;
  dcb.fOutxDsrFlow = FALSE;
  dcb.fDtrControl = DTR_CONTROL_ENABLE;
  dcb.fRtsControl = RTS_CONTROL_ENABLE;
  dcb.fOutX = FALSE;
  dcb.fInX = FALSE;
  if (SetCommState(handle, &dcb) == 0) {
    return utils::ErrorCode::kPortConfigFailed;
  }

  // A read returns once data arrives, or after kReadTotalTimeoutMs.
  COMMTIMEOUTS timeouts{};
  timeouts.ReadIntervalTimeout = MAXDWORD;
  timeouts.ReadTotalTimeoutMultiplier = MAXDWORD;
  timeouts.ReadTotalTimeoutConstant = kReadTotalTimeoutMs;
  timeouts.WriteTotalTimeoutMultiplier = 0;
  timeouts.WriteTotalTimeoutConstant = kWriteTimeoutMs;
  if (SetCommTimeouts(handle, &timeouts) == 0) {
    return utils::ErrorCode::kPortConfigFailed;
  }

  SetupComm(handle, kDriverBufferSize, kDriverBufferSize);
  PurgeComm(handle, PURGE_RXCLEAR | PURGE_TXCLEAR);
  return utils::ErrorCode::kOk;
}
#else
namespace fs = std::filesystem;

// The handle is the descriptor plus one, so descriptor 0 is not a null handle.
void* ToHandle(int fd) {
  // NOLINTBEGIN(performance-no-int-to-ptr)
  return reinterpret_cast<void*>(static_cast<std::intptr_t>(fd) + 1);
  // NOLINTEND(performance-no-int-to-ptr)
}

int ToFd(void* handle) {
  return static_cast<int>(reinterpret_cast<std::intptr_t>(handle) - 1);
}

/** @brief Maps a numeric baud rate to its termios constant. */
utils::ErrorCode MapBaudRate(uint32_t baud, speed_t* speed) {
  struct Entry {
    uint32_t rate;
    speed_t constant;
  };
  static constexpr std::array<Entry, 15> kTable{{
      {1200, B1200},
      {2400, B2400},
      {4800, B4800},
      {9600, B9600},
      {19200, B19200},
      {38400, B38400},
      {57600, B57600},
      {115200, B115200},
      {230400, B230400},
      {460800, B460800},
      {921600, B921600},
      {1000000, B1000000},
      {2000000, B2000000},
      {3000000, B3000000},
      {4000000, B4000000},
  }};
  const auto* const it =
      std::find_if(kTable.begin(), kTable.end(),
                   [baud](const Entry& entry) { return entry.rate == baud; });
  if (it == kTable.end()) {
    return utils::ErrorCode::kInvalidBaudRate;
  }
  *speed = it->constant;
  return utils::ErrorCode::kOk;
}

/** @brief Reads the first line of a file with trailing blanks removed. */
std::string ReadFirstLine(const fs::path& path) {
  std::ifstream file(path);
  std::string line;
  std::getline(file, line);
  while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
    line.pop_back();
  }
  return line;
}

/** @brief Walks up from @p start to the USB device directory (has idVendor). */
bool FindUsbDeviceDir(const fs::path& start, fs::path* usb_dir) {
  std::error_code ec;
  fs::path current = fs::canonical(start, ec);
  if (ec) {
    return false;
  }
  while (current != current.parent_path()) {
    if (fs::exists(current / "idVendor", ec)) {
      *usb_dir = current;
      return true;
    }
    current = current.parent_path();
  }
  return false;
}

/** @brief Parses up to four hexadecimal digits. */
bool ParseHex16(const std::string& text, uint16_t* value) {
  uint32_t raw = 0;
  const char* const begin = text.data();
  const char* const end = begin + text.size();
  const auto res = std::from_chars(begin, end, raw, 16);
  if (text.empty() || res.ec != std::errc() || res.ptr != end ||
      raw > 0xFFFFU) {
    return false;
  }
  *value = static_cast<uint16_t>(raw);
  return true;
}

/** @brief Lists the ttyUSB and ttyACM ports, marking those matching the vendor
 * ID. */
utils::ErrorCode ListSerialPorts(std::vector<DeviceState>* devices,
                                 uint16_t expected_vendor_id) {
  std::error_code ec;
  fs::directory_iterator it("/sys/class/tty", ec);
  if (ec) {
    return utils::ErrorCode::kPortScanFailed;
  }

  for (const fs::directory_entry& entry : it) {
    const std::string name = entry.path().filename().string();
    if (name.rfind("ttyUSB", 0) != 0 && name.rfind("ttyACM", 0) != 0) {
      continue;
    }

    DeviceState device;
    device.port_name = "/dev/" + name;
    device.device_name = device.port_name;
    device.connection_state = ConnectionState::kConnected;

    fs::path usb_dir;
    if (FindUsbDeviceDir(entry.path() / "device", &usb_dir)) {
      const std::string product = ReadFirstLine(usb_dir / "product");
      if (!product.empty()) {
        device.device_name = product;
      }
      uint16_t vendor_id = 0;
      device.supported =
          ParseHex16(ReadFirstLine(usb_dir / "idVendor"), &vendor_id) &&
          vendor_id == expected_vendor_id;
    }
    devices->push_back(device);
  }
  return utils::ErrorCode::kOk;
}

/** @brief Sets raw 8N1, no flow control, the baud rate and read timeout. */
utils::ErrorCode ConfigurePort(void* handle, uint32_t baud_rate) {
  const int fd = ToFd(handle);
  speed_t speed = B0;
  const utils::ErrorCode baud_status = MapBaudRate(baud_rate, &speed);
  if (!utils::IsOk(baud_status)) {
    return baud_status;
  }

  termios tty{};
  if (tcgetattr(fd, &tty) != 0) {
    return utils::ErrorCode::kPortConfigFailed;
  }
  cfmakeraw(&tty);
  tty.c_cflag |= (CLOCAL | CREAD);
  tty.c_cflag &= ~(CSTOPB | CRTSCTS);
  // A read returns once data arrives, or after VTIME tenths of a second.
  tty.c_cc[VMIN] = 0;
  tty.c_cc[VTIME] = 10;
  if (cfsetispeed(&tty, speed) != 0 || cfsetospeed(&tty, speed) != 0 ||
      tcsetattr(fd, TCSANOW, &tty) != 0) {
    return utils::ErrorCode::kPortConfigFailed;
  }

  int lines = TIOCM_DTR | TIOCM_RTS;
  static_cast<void>(ioctl(fd, TIOCMBIS, &lines));
  tcflush(fd, TCIOFLUSH);
  return utils::ErrorCode::kOk;
}
#endif

/** @brief Creates the serial link for @p role, or null if it has none yet. */
std::unique_ptr<ISerialLink> CreateSerialLink(DeviceRole role) {
  switch (role) {
    case DeviceRole::kInjector:
      return std::make_unique<InjectorStm32WbSerialLink>();
    default:
      return nullptr;  // TODO(nawalhussein): add the DUT and sniffer links.
  }
}
}  // namespace

DeviceManager::DeviceManager() {
  links_.emplace(DeviceRole::kInjector,
                 CreateSerialLink(DeviceRole::kInjector));
  // TODO(nawalhussein): add the DUT and sniffer links.
}

DeviceManager::~DeviceManager() {
  for (auto& entry : open_ports_) {
    ReleasePort(&entry.second);
  }
}

void DeviceManager::ReleasePort(PortEntry* entry) {
  if (entry->handle != nullptr) {
#ifdef _WIN32
    CloseHandle(static_cast<HANDLE>(entry->handle));
#else
    close(ToFd(entry->handle));
#endif
    entry->handle = nullptr;
  }
  entry->applied_baud = 0;
}

utils::ErrorCode DeviceManager::SendFrame(void* handle_ptr,
                                          const std::string& frame) {
  if (handle_ptr == nullptr || frame.empty()) {
    return utils::ErrorCode::kInvalidArgument;
  }

  // A write may be partial, so loop until the whole frame is out.
#ifdef _WIN32
  auto* const handle = static_cast<HANDLE>(handle_ptr);
  std::size_t total_written = 0;
  while (total_written < frame.size()) {
    DWORD written = 0;
    const auto remaining = static_cast<DWORD>(frame.size() - total_written);
    if (WriteFile(handle, frame.data() + total_written, remaining, &written,
                  nullptr) == 0 ||
        written == 0) {
      return utils::ErrorCode::kWriteFailed;
    }
    total_written += written;
  }
#else
  const int fd = ToFd(handle_ptr);
  std::size_t total_written = 0;
  while (total_written < frame.size()) {
    const ssize_t written =
        write(fd, frame.data() + total_written, frame.size() - total_written);
    if (written < 0 && errno == EINTR) {
      continue;
    }
    if (written <= 0) {
      return utils::ErrorCode::kWriteFailed;
    }
    total_written += static_cast<std::size_t>(written);
  }
#endif
  return utils::ErrorCode::kOk;
}

utils::ErrorCode DeviceManager::ReceiveFrame(void* handle_ptr,
                                             std::string* frame) {
  if (handle_ptr == nullptr || frame == nullptr) {
    return utils::ErrorCode::kInvalidArgument;
  }

  frame->clear();
  std::array<char, kReadChunkSize> buffer{};
  // Keep reading while chunks come back full. A short read means the data
  // is exhausted.
#ifdef _WIN32
  auto* const handle = static_cast<HANDLE>(handle_ptr);
  for (;;) {
    DWORD read = 0;
    if (ReadFile(handle, buffer.data(), static_cast<DWORD>(buffer.size()),
                 &read, nullptr) == 0) {
      return utils::ErrorCode::kReadFailed;
    }
    if (read == 0) {
      break;
    }
    frame->append(buffer.data(), read);
    if (read < buffer.size()) {
      break;
    }
  }
#else
  const int fd = ToFd(handle_ptr);
  for (;;) {
    const ssize_t read = ::read(fd, buffer.data(), buffer.size());
    if (read < 0 && errno == EINTR) {
      continue;
    }
    if (read < 0) {
      return utils::ErrorCode::kReadFailed;
    }
    if (read == 0) {
      break;
    }
    frame->append(buffer.data(), static_cast<std::size_t>(read));
    if (static_cast<std::size_t>(read) < buffer.size()) {
      break;
    }
  }
#endif
  if (frame->empty()) {
    return utils::ErrorCode::kTimeout;
  }
  return utils::ErrorCode::kOk;
}

void DeviceManager::NotifySubscribers(DeviceEvent event,
                                      const DeviceState& device) {
  // Iterate over a copy, and re-check membership, so a subscriber may
  // unsubscribe from inside its callback.
  const std::vector<IDeviceSubscriber*> snapshot = subscribers_;
  for (IDeviceSubscriber* subscriber : snapshot) {
    if (std::find(subscribers_.begin(), subscribers_.end(), subscriber) !=
        subscribers_.end()) {
      subscriber->Update(event, device);
    }
  }
}

utils::ErrorCode DeviceManager::GetLink(DeviceRole role, ISerialLink*& link) {
  if (role == DeviceRole::kNone) {
    return utils::ErrorCode::kInvalidArgument;
  }
  const auto entry = links_.find(role);
  if (entry == links_.end()) {
    return utils::ErrorCode::kNotSupportedFunctionality;
  }
  link = entry->second.get();
  return utils::ErrorCode::kOk;
}

utils::ErrorCode DeviceManager::ScanPorts(const ConfigMap& config) {
  uint16_t expected_vendor_id = 0;
  const utils::ErrorCode vendor_status =
      ResolveVendorId(config, &expected_vendor_id);
  if (!utils::IsOk(vendor_status)) {
    return vendor_status;
  }

  std::vector<DeviceState> found;
  const utils::ErrorCode result = ListSerialPorts(&found, expected_vendor_id);
  if (!utils::IsOk(result)) {
    return result;
  }

  for (const DeviceState& device : found) {
    UpdateDevice(device);
  }

  // Devices missing from the scan were unplugged.
  for (auto& entry : devices_) {
    DeviceState& device = entry.second;
    const bool present = std::any_of(found.begin(), found.end(),
                                     [&entry](const DeviceState& other) {
                                       return other.port_name == entry.first;
                                     });
    if (!present && device.connection_state == ConnectionState::kConnected) {
      static_cast<void>(ClosePort(entry.first));
      device.connection_state = ConnectionState::kDisconnected;
      device.health = DeviceHealth::kUnknown;
      NotifySubscribers(DeviceEvent::kDisconnected, device);
    }
  }
  return utils::ErrorCode::kOk;
}

void DeviceManager::UpdateDevice(const DeviceState& found) {
  const auto existing = devices_.find(found.port_name);
  if (existing == devices_.end()) {
    devices_.emplace(found.port_name, found);
    NotifySubscribers(DeviceEvent::kAdded, found);
    return;
  }

  // Notify only when something changed, so repeated scans stay quiet.
  DeviceState& device = existing->second;
  if (device.device_name == found.device_name &&
      device.supported == found.supported &&
      device.connection_state == ConnectionState::kConnected) {
    return;
  }
  device.device_name = found.device_name;
  device.supported = found.supported;
  device.connection_state = ConnectionState::kConnected;
  NotifySubscribers(DeviceEvent::kUpdated, device);
}

std::vector<DeviceState> DeviceManager::ShowDevices() const {
  std::vector<DeviceState> result;
  result.reserve(devices_.size());

  for (const auto& entry : devices_) {
    result.push_back(entry.second);
  }
  return result;
}

utils::ErrorCode DeviceManager::GetDevice(DeviceRole role,
                                          DeviceState* device) const {
  if (device == nullptr) {
    return utils::ErrorCode::kInvalidArgument;
  }
  const auto match = std::find_if(
      devices_.begin(), devices_.end(),
      [role](const auto& entry) { return entry.second.role == role; });
  if (match == devices_.end()) {
    return utils::ErrorCode::kRoleNotAssigned;
  }
  *device = match->second;
  return utils::ErrorCode::kOk;
}

ConnectionState DeviceManager::GetConnectionState() const {
  const bool connected =
      std::any_of(devices_.begin(), devices_.end(), [](const auto& entry) {
        return entry.second.connection_state == ConnectionState::kConnected;
      });
  return connected ? ConnectionState::kConnected
                   : ConnectionState::kDisconnected;
}

utils::ErrorCode DeviceManager::SetRole(const std::string& port_name,
                                        DeviceRole role) {
  const auto target = devices_.find(port_name);
  if (target == devices_.end()) {
    return utils::ErrorCode::kPortNotFound;
  }
  if (target->second.role == role) {
    return utils::ErrorCode::kOk;
  }
  if (role != DeviceRole::kNone && !target->second.supported) {
    return utils::ErrorCode::kDeviceNotSupported;
  }

  // A role has one holder, so take it from the previous one.
  if (role != DeviceRole::kNone) {
    for (auto& entry : devices_) {
      if (entry.first != port_name && entry.second.role == role) {
        entry.second.role = DeviceRole::kNone;
        NotifySubscribers(DeviceEvent::kUpdated, entry.second);
      }
    }
  }

  target->second.role = role;
  NotifySubscribers(DeviceEvent::kUpdated, target->second);
  return utils::ErrorCode::kOk;
}

utils::ErrorCode DeviceManager::SetBaudRate(const std::string& port_name,
                                            const ConfigMap& config) {
  const auto target = devices_.find(port_name);
  if (target == devices_.end()) {
    return utils::ErrorCode::kPortNotFound;
  }

  uint32_t rate = 0;
  const utils::ErrorCode status = ResolveBaudRate(config, &rate);
  if (!utils::IsOk(status)) {
    return status;
  }

  if (target->second.baud_rate != rate) {
    target->second.baud_rate = rate;
    NotifySubscribers(DeviceEvent::kUpdated, target->second);
  }
  return utils::ErrorCode::kOk;
}

utils::ErrorCode DeviceManager::SetHealth(const std::string& port_name,
                                          DeviceHealth health) {
  const auto target = devices_.find(port_name);
  if (target == devices_.end()) {
    return utils::ErrorCode::kPortNotFound;
  }
  if (target->second.health != health) {
    target->second.health = health;
    NotifySubscribers(DeviceEvent::kUpdated, target->second);
  }
  return utils::ErrorCode::kOk;
}

utils::ErrorCode DeviceManager::OpenPort(const std::string& port_name) {
  const auto target = devices_.find(port_name);
  if (target == devices_.end()) {
    return utils::ErrorCode::kPortNotFound;
  }
  if (open_ports_.find(port_name) != open_ports_.end()) {
    return utils::ErrorCode::kOk;
  }

#ifdef _WIN32
  // The \\.\ prefix is required for COM ports above COM9.
  const std::string path = R"(\\.\)" + port_name;
  const HANDLE handle = CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE,
                                    0, nullptr, OPEN_EXISTING, 0, nullptr);
  if (handle == INVALID_HANDLE_VALUE) {
    return utils::ErrorCode::kPortOpenFailed;
  }
#else
  // Open non-blocking so open() cannot hang on modem lines, then switch to
  // blocking reads and take exclusive access.
  const int fd = open(port_name.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
  if (fd < 0) {
    return utils::ErrorCode::kPortOpenFailed;
  }
  const int flags = fcntl(fd, F_GETFL);
  if (ioctl(fd, TIOCEXCL) != 0 || flags < 0 ||
      fcntl(fd, F_SETFL, flags & ~O_NONBLOCK) != 0) {
    close(fd);
    return utils::ErrorCode::kPortOpenFailed;
  }
  void* const handle = ToHandle(fd);
#endif

  PortEntry entry;
  entry.handle = handle;
  const auto link = links_.find(target->second.role);
  if (link != links_.end()) {
    const uint32_t rate = target->second.baud_rate;
    const utils::ErrorCode status = ConfigurePort(handle, rate);
    if (!utils::IsOk(status)) {
      ReleasePort(&entry);
      return status;
    }
    entry.applied_baud = rate;
    link->second->Attach(handle);
  }
  open_ports_.emplace(port_name, std::move(entry));
  return utils::ErrorCode::kOk;
}

utils::ErrorCode DeviceManager::ClosePort(const std::string& port_name) {
  const auto port = open_ports_.find(port_name);
  if (port == open_ports_.end()) {
    return utils::ErrorCode::kPortNotOpen;
  }
  for (auto& link : links_) {
    link.second->Detach(port->second.handle);
  }
  ReleasePort(&port->second);
  open_ports_.erase(port);
  return utils::ErrorCode::kOk;
}

utils::ErrorCode DeviceManager::Subscribe(IDeviceSubscriber* subscriber) {
  if (subscriber == nullptr) {
    return utils::ErrorCode::kInvalidArgument;
  }
  if (std::find(subscribers_.begin(), subscribers_.end(), subscriber) ==
      subscribers_.end()) {
    subscribers_.push_back(subscriber);
  }
  return utils::ErrorCode::kOk;
}

void DeviceManager::Unsubscribe(IDeviceSubscriber* subscriber) {
  subscribers_.erase(
      std::remove(subscribers_.begin(), subscribers_.end(), subscriber),
      subscribers_.end());
}
}  // namespace device_manager
}  // namespace core
}  // namespace stfuzz
