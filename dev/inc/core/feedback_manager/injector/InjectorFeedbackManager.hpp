#pragma once

#include <chrono>
#include <string>

#include "core/adaptor/AdaptorConfigInterface.hpp"
#include "core/adaptor/AdaptorInterface.hpp"
#include "core/feedback_manager/FeedbackManagerInterface.hpp"
#include "utils/ErrorCode.hpp"

namespace stfuzz {
namespace core {
namespace feedback_manager {

/**
 * @brief Collects the injector's reply to a command and extracts its status.
 *
 * Config keys used (defined in the injector config tables):
 * fb_timeout_ms, fb_result, fb_last_tx_result, fb_tx_timeout,
 * fb_tx_complete, fb_tx_complete_failed.
 */
class InjectorFeedbackManager final : public IFeedbackManager {
 public:
  /**
   * @param adaptor Adaptor used to receive the injector's reply.
   * @param config  Config holding the fb_* templates and fb_timeout_ms.
   */
  InjectorFeedbackManager(adaptor::IAdaptor& adaptor,
                          const adaptor::IAdaptorConfig& config);

  /**
   * @brief Blocks until a complete reply has arrived, then parses it.
   *
   * Calls adaptor.Receive() repeatedly and appends the fragments. kTimeout
   * from Receive() means "nothing yet, try again". The reply is complete when
   * the fb_result line has been parsed.
   *
   * @param[out] out Parsed values keyed by config key (fb_result, ...).
   * @return kOk, kTimeout when fb_timeout_ms passes without a full reply, or
   *         the error returned by Receive().
   */
  [[nodiscard]] stfuzz::utils::ErrorCode Collect(FeedbackMap& out) override;

 private:
  /**
   * @brief Splits text into lines, trims them, and matches each against the
   *        fb_* templates with SerDes::Deserialize.
   * @return true once the fb_result line has been found; out is then filled.
   */
  [[nodiscard]] bool Parse(const std::string& text, FeedbackMap& out) const;

  adaptor::IAdaptor& adaptor_;
  const adaptor::ConfigMap config_;
  std::chrono::milliseconds timeout_;
};

}  // namespace feedback_manager
}  // namespace core
}  // namespace stfuzz
