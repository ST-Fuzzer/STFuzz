#include "core/feedback_manager/injector/InjectorFeedbackManager.hpp"

#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <sstream>
#include <string>
#include <variant>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/adaptor/AdaptorInterface.hpp"
#include "utils/ErrorCode.hpp"
#include "utils/SerDes.hpp"

namespace stfuzz {
namespace core {
namespace feedback_manager {

namespace {

/** @brief Timeout used when `fb_timeout_ms` is missing or invalid. */
constexpr int64_t kDefaultTimeoutMs = 3000;

/** @brief Config key of the line that ends a reply. */
constexpr const char* kResultKey = "fb_result";

/** @brief Config keys of the other feedback lines. They may come in any
 *         order and are optional. */
constexpr std::array<const char*, 4> kExtraKeys{
    "fb_last_tx_result", "fb_tx_timeout", "fb_tx_complete",
    "fb_tx_complete_failed"};

/** @brief Returns @p s without leading and trailing whitespace. */
std::string Trim(const std::string& s) {
  const std::size_t first = s.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) {
    return "";
  }
  const std::size_t last = s.find_last_not_of(" \t\r\n");
  return s.substr(first, last - first + 1);
}

}  // namespace

InjectorFeedbackManager::InjectorFeedbackManager(
    adaptor::IAdaptor& adaptor, const adaptor::IAdaptorConfig& config)
    : adaptor_(adaptor),
      config_(config.Entries()),
      timeout_(kDefaultTimeoutMs) {
  // Keep the default if the config has no valid timeout.
  const auto it = config_.find("fb_timeout_ms");
  if (it == config_.end()) {
    return;
  }
  int64_t ms = 0;
  const char* begin = it->second.data();
  const char* end = begin + it->second.size();
  if (std::from_chars(begin, end, ms).ec == std::errc() && ms > 0) {
    timeout_ = std::chrono::milliseconds(ms);
  }
}

stfuzz::utils::ErrorCode InjectorFeedbackManager::Collect(FeedbackMap& out) {
  out.clear();
  std::string text;
  const auto deadline = std::chrono::steady_clock::now() + timeout_;

  while (std::chrono::steady_clock::now() < deadline) {
    adaptor::AdaptorMessage message;
    const stfuzz::utils::ErrorCode code = adaptor_.Receive(message);
    // Nothing arrived yet. Receive() waits about a second, so no busy loop.
    if (code == stfuzz::utils::ErrorCode::kTimeout) {
      continue;
    }
    if (!stfuzz::utils::IsOk(code)) {
      return code;
    }
    if (const auto* part = std::get_if<std::string>(&message.data)) {
      text += *part;
    }
    // A reply can arrive in fragments, so parse everything received so far.
    if (Parse(text, out)) {
      return stfuzz::utils::ErrorCode::kOk;
    }
  }
  return stfuzz::utils::ErrorCode::kTimeout;
}

bool InjectorFeedbackManager::Parse(const std::string& text,
                                    FeedbackMap& out) const {
  bool result_found = false;
  std::istringstream lines(text);
  std::string raw;
  while (std::getline(lines, raw)) {
    const std::string line = Trim(raw);
    if (line.empty()) {
      continue;
    }

    // The result line ends the reply; the other lines are optional details.
    std::string value;
    if (stfuzz::utils::IsOk(stfuzz::utils::SerDes::Deserialize(
            config_, kResultKey, line, value))) {
      out[kResultKey] = Trim(value);
      result_found = true;
      continue;
    }
    for (const char* key : kExtraKeys) {
      if (stfuzz::utils::IsOk(
              stfuzz::utils::SerDes::Deserialize(config_, key, line, value))) {
        out[key] = Trim(value);
        break;
      }
    }
  }
  return result_found;
}

}  // namespace feedback_manager
}  // namespace core
}  // namespace stfuzz
