#include <gtest/gtest.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "core/adaptor/injector/InjectorConfig.hpp"
#include "core/adaptor/injector/InjectorController.hpp"
#include "core/campaign/CampaignManager.hpp"
#include "core/device_manager/DeviceManager.hpp"
#include "core/device_manager/DeviceTypes.hpp"
#include "core/device_manager/SerialLinkInterface.hpp"
#include "core/device_manager/SerialLinkSubscriber.hpp"
#include "core/feedback_manager/injector/InjectorFeedbackManager.hpp"
#include "core/main_controller/MainController.hpp"
#include "utils/ErrorCode.hpp"

// clang-format off
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#elif defined(__linux__)
#include <unistd.h>

#include <fstream>
#endif
// clang-format on

namespace stfuzz {
namespace controller {
namespace {

using core::adaptor::Device;
using core::adaptor::InjectorConfig;
using core::adaptor::Protocol;
using core::adaptor::injector::InjectorController;
using core::campaign::CampaignManager;
using core::campaign::CampaignState;
using core::device_manager::DeviceManager;
using core::device_manager::DeviceRole;
using core::device_manager::FrameDirection;
using core::device_manager::ISerialLink;
using core::device_manager::ISerialLinkSubscriber;
using core::feedback_manager::InjectorFeedbackManager;
using utils::ErrorCode;

using Clock = std::chrono::steady_clock;

// Endurance configuration.

#ifdef _WIN32
constexpr auto kPortName = "COM7";
#else
constexpr auto kPortName = "/dev/ttyACM0";
#endif

constexpr std::size_t kCampaignCount = 10;
constexpr std::size_t kPacketsPerCampaign = 50;
constexpr std::size_t kSingleCampaignFrames = 500;

constexpr unsigned int kRandomSeed = 42;

constexpr auto kPollInterval = std::chrono::milliseconds(50);
constexpr auto kReportInterval = std::chrono::seconds(5);
constexpr auto kProgressTimeout = std::chrono::seconds(15);

constexpr int kMacHeaderSize = 7;
constexpr int kFcsSize = 2;
constexpr int kMaxFrameSize = 127;

constexpr int kMaxPayloadSize = kMaxFrameSize - kMacHeaderSize - kFcsSize;
constexpr int kMaxRawFrameSize = kMaxFrameSize - kFcsSize;

constexpr std::size_t kFrameGroupSize = 7;
constexpr std::size_t kStructuredFrameCount = 4;

enum class EnduranceMode { kSingleCampaign, kMultipleCampaigns };

class EnduranceMonitor final : public ISerialLinkSubscriber {
 public:
  EnduranceMonitor(ISerialLink& link, std::size_t planned);

  ~EnduranceMonitor() override;

  void Start();
  void CampaignStarted();
  void CampaignEnded(CampaignState state);

  void Update(FrameDirection direction, DeviceRole role,
              const std::string& frame) override;

  bool RecordResult(const TestInfo& result, bool tx_ok,
                    bool random_negative);

  void CheckTotals(std::size_t expected_campaigns);
  void Report(bool final = false);

 private:
  ISerialLink& link_;

  const std::size_t planned_;

  std::mutex mutex_;
  std::deque<Clock::time_point> send_times_;

  std::size_t campaigns_ = 0;
  std::size_t finished_ = 0;
  std::size_t processed_ = 0;
  std::size_t successful_ = 0;
  std::size_t random_negative_ = 0;
  std::size_t failed_ = 0;
  std::size_t timeouts_ = 0;
  std::size_t previous_ = 0;
  std::size_t timed_ = 0;

  double total_ms_ = 0.0;
  double max_ms_ = 0.0;

  Clock::time_point start_;
  Clock::time_point last_report_;

  std::optional<double> initial_memory_;
  std::optional<double> peak_memory_;
};

std::vector<std::string> GenerateFrames(std::size_t count,
                                        std::mt19937& generator,
                                        unsigned int& sequence);

void RunCampaign(MainController& controller, CampaignManager& campaign,
                 EnduranceMonitor& monitor,
                 const std::vector<std::string>& frames);

// Stage 1: Backend initialization and test orchestration.

void RunEndurance(EnduranceMode mode) {
  bool connected = false;

  const bool single = mode == EnduranceMode::kSingleCampaign;

  const std::size_t campaigns = single ? 1U : kCampaignCount;

  const std::size_t packets =
      single ? kSingleCampaignFrames : kPacketsPerCampaign;

  const std::size_t total = campaigns * packets;

  ASSERT_GT(campaigns, 0U);
  ASSERT_GT(packets, 0U);

  InjectorConfig config(Device::kStm32wb55, Protocol::kIeee802154);

  std::string baud_text;
  ASSERT_EQ(config.GetValue(baud_text, "baud_rate"), ErrorCode::kOk);

  int baud_rate = 0;

  const auto* end = baud_text.data() + baud_text.size();
  const auto parsed = std::from_chars(baud_text.data(), end, baud_rate);

  ASSERT_EQ(parsed.ec, std::errc{});
  ASSERT_EQ(parsed.ptr, end);
  ASSERT_GT(baud_rate, 0);

  DeviceManager device_manager;

  ISerialLink* link = nullptr;

  ASSERT_EQ(device_manager.GetLink(DeviceRole::kInjector, link),
            ErrorCode::kOk);

  ASSERT_NE(link, nullptr);

  EnduranceMonitor monitor(*link, total);

  InjectorController injector(config, *link);
  InjectorFeedbackManager feedback(injector, config);
  CampaignManager campaign(injector, feedback);

  MainController controller(device_manager, campaign, config);

  controller.on_device = [&connected](const DeviceInfo& info) {
    if (info.role == DeviceRole::kInjector) {
      connected = info.link == LinkState::kConnected;
    }
  };

  controller.on_log = [](const std::string& message) {
    std::cout << "[ BACKEND ] " << message << '\n';
  };

  controller.RefreshPorts();

  controller.Connect(DeviceRole::kInjector, kPortName, baud_rate, "STM32WB55");

  ASSERT_TRUE(connected) << "Failed to connect injector on " << kPortName;

  std::cout << "\n========== STFuzz Endurance ==========\n"
            << "Mode: " << (single ? "Single campaign" : "Multiple campaigns")
            << "\nPort: " << kPortName << "\nBaud rate: " << baud_rate
            << "\nCampaigns: " << campaigns
            << "\nFrames per campaign: " << packets
            << "\nTotal frames: " << total << "\nRandom seed: " << kRandomSeed
            << "\n======================================\n";

  std::mt19937 generator(kRandomSeed);
  unsigned int sequence = 0;

  monitor.Start();

  for (std::size_t i = 0; i < campaigns; ++i) {
    const auto frames = GenerateFrames(packets, generator, sequence);

    RunCampaign(controller, campaign, monitor, frames);

    if (campaign.State() != CampaignState::kFinished) {
      break;
    }
  }

  monitor.CheckTotals(campaigns);
  monitor.Report(true);

  controller.ExitRun();

  EXPECT_FALSE(connected);
}

TEST(BackendEnduranceTest, SingleCampaign) {
  RunEndurance(EnduranceMode::kSingleCampaign);
}

TEST(BackendEnduranceTest, MultipleCampaigns) {
  RunEndurance(EnduranceMode::kMultipleCampaigns);
}

// Stage 2: Frame generation and campaign execution.

std::vector<std::string> GenerateFrames(
    std::size_t count, std::mt19937& generator,
    unsigned int& sequence) {
  std::uniform_int_distribution<int> byte(0, 255);
  std::uniform_int_distribution<int> payload_size(1, kMaxPayloadSize);
  std::uniform_int_distribution<int> raw_size(1, kMaxRawFrameSize);

  std::vector<std::string> frames;
  frames.reserve(count);

  for (std::size_t i = 0; i < count; ++i) {
    const bool fully_random = i % kFrameGroupSize >= kStructuredFrameCount;

    const int size =
        fully_random ? raw_size(generator) : payload_size(generator);

    const int length =
        size + kFcsSize + (fully_random ? 0 : kMacHeaderSize);

    std::ostringstream frame;

    frame << std::uppercase << std::hex << std::setfill('0')
          << "TX_start 0x" << std::setw(2) << length;

    if (!fully_random) {
      frame << ",0x01,0x08,0x" << std::setw(2) << sequence
            << ",0x22,0x11,0xFF,0xFF";
    }

    for (int j = 0; j < size; ++j) {
      frame << ",0x" << std::setw(2) << byte(generator);
    }

    frames.push_back(frame.str());

    sequence = (sequence + 1U) % 256U;
  }

  return frames;
}

bool CheckTxFeedback(const TestInfo& result) {
  const auto matches = [&](const char* key, const char* expected,
                           bool required = true) {
    const auto entry = result.feedback.find(key);

    return entry == result.feedback.end() ? !required
                                          : entry->second == expected;
  };

  return matches("fb_result", "0") && matches("fb_last_tx_result", "0x00") &&
         matches("fb_tx_complete", "1") &&
         matches("fb_tx_timeout", "0", false) &&
         matches("fb_tx_complete_failed", "0", false);
}

void RunCampaign(MainController& controller, CampaignManager& campaign,
                 EnduranceMonitor& monitor,
                 const std::vector<std::string>& frames) {
  std::size_t received = 0;

  controller.on_test = [&](const TestInfo& result) {
    SCOPED_TRACE(result.frame);

    const std::size_t index = received++;
    ASSERT_LT(index, frames.size());
    EXPECT_EQ(result.number, index + 1);
    EXPECT_EQ(result.frame, frames[index]);

    const bool tx_ok = CheckTxFeedback(result);
    bool random_negative = false;

    if (index % kFrameGroupSize >= kStructuredFrameCount &&
        result.status == "Response" && !tx_ok) {
      const auto entry = result.feedback.find("fb_result");
      if (entry != result.feedback.end()) {
        int code = 0;
        const char* end = entry->second.data() + entry->second.size();
        const auto parsed = std::from_chars(entry->second.data(), end, code);
        random_negative =
            parsed.ec == std::errc{} && parsed.ptr == end && code != 0;
      }
    }

    EXPECT_TRUE(monitor.RecordResult(result, tx_ok, random_negative))
        << "Missing serial write timestamp";
  };

  std::string packets;

  for (const auto& frame : frames) {
    packets += frame + '\n';
  }

  controller.SetPacketsText(packets);

  monitor.CampaignStarted();

  controller.StartCampaign();

  auto last_progress = Clock::now();
  std::size_t previous = 0;

  while (true) {
    controller.Poll();

    if (received != previous) {
      previous = received;
      last_progress = Clock::now();
    }

    monitor.Report();

    if (campaign.State() != CampaignState::kRunning) {
    break;
    }

    if (Clock::now() - last_progress > kProgressTimeout) {
      ADD_FAILURE() << "Campaign stopped making progress";
      break;
    }

    std::this_thread::sleep_for(kPollInterval);
  }

  const auto stop_result = campaign.Stop();

  controller.Poll();
  controller.on_test = {};

  monitor.CampaignEnded(campaign.State());

  ASSERT_EQ(stop_result, ErrorCode::kOk);

  ASSERT_EQ(campaign.State(), CampaignState::kFinished);

  const auto stats = campaign.Stats();

  EXPECT_EQ(received, frames.size());
  EXPECT_EQ(stats.total, frames.size());
  EXPECT_EQ(stats.sent, frames.size());
  EXPECT_EQ(stats.responses, frames.size());

  EXPECT_EQ(stats.failed, 0U);
  EXPECT_EQ(stats.timeouts, 0U);
  EXPECT_EQ(stats.errors, 0U);
}

// Stage 3: Monitoring and reporting.

std::optional<double> ReadMemoryMiB() {
  constexpr double kBytesPerMiB = 1024.0 * 1024.0;

#ifdef _WIN32

  PROCESS_MEMORY_COUNTERS counters{};
  counters.cb = static_cast<DWORD>(sizeof(counters));

  if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, counters.cb) != 0) {
    return static_cast<double>(counters.WorkingSetSize) / kBytesPerMiB;
  }

#elif defined(__linux__)

  std::ifstream statm("/proc/self/statm");

  std::uint64_t total_pages = 0;
  std::uint64_t resident_pages = 0;

  const long page_size = sysconf(_SC_PAGESIZE);

  if ((statm >> total_pages >> resident_pages) && page_size > 0) {
    return static_cast<double>(resident_pages) *
           static_cast<double>(page_size) / kBytesPerMiB;
  }

#endif

  return std::nullopt;
}

std::string FormatValue(std::optional<double> value) {
  if (!value) {
    return "N/A";
  }

  std::ostringstream output;
  output << std::fixed << std::setprecision(2) << *value;

  return output.str();
}

EnduranceMonitor::EnduranceMonitor(ISerialLink& link, std::size_t planned)
    : link_(link), planned_(planned) {
  link_.Subscribe(this);
}

EnduranceMonitor::~EnduranceMonitor() { link_.Unsubscribe(this); }

void EnduranceMonitor::Start() {
  start_ = Clock::now();
  last_report_ = start_;

  initial_memory_ = ReadMemoryMiB();
  peak_memory_ = initial_memory_;

  std::cout << '\n'
            << std::setw(12) << "Elapsed(s)" << std::setw(12) << "Campaigns"
            << std::setw(12) << "Processed" << std::setw(12) << "Progress(%)"
            << std::setw(12) << "Random neg" << std::setw(10) << "Errors"
            << std::setw(10) << "Timeouts"
            << std::setw(10) << "FPS" << std::setw(12) << "RAM(MiB)" << '\n'
            << std::flush;
}

void EnduranceMonitor::CampaignStarted() { ++campaigns_; }

void EnduranceMonitor::CampaignEnded(CampaignState state) {
  if (state == CampaignState::kFinished) {
    ++finished_;
  }
}

void EnduranceMonitor::Update(FrameDirection direction, DeviceRole role,
                              const std::string& /*frame*/) {
  if (direction != FrameDirection::kSent || role != DeviceRole::kInjector) {
    return;
  }

  std::lock_guard<std::mutex> lock(mutex_);

  send_times_.push_back(Clock::now());
}

bool EnduranceMonitor::RecordResult(const TestInfo& result, bool tx_ok,
                                    bool random_negative) {
  ++processed_;
  if (result.status == "Response" && tx_ok) {
    ++successful_;
  } else if (result.status == "Timeout") {
    ++timeouts_;
  } else if (random_negative) {
    ++random_negative_;
  } else {
    ++failed_;
  }

  if (result.status == "Send failed") {
    return true;
  }

  const auto now = Clock::now();

  std::lock_guard<std::mutex> lock(mutex_);

  if (send_times_.empty()) {
    return false;
  }

  const auto sent_at = send_times_.front();
  send_times_.pop_front();

  if (result.status == "Response") {
    const double ms =
        std::chrono::duration<double, std::milli>(now - sent_at).count();

    total_ms_ += ms;
    max_ms_ = std::max(max_ms_, ms);

    ++timed_;
  }

  return true;
}

void EnduranceMonitor::CheckTotals(std::size_t expected_campaigns) {
  std::lock_guard<std::mutex> lock(mutex_);

  EXPECT_TRUE(send_times_.empty());

  EXPECT_EQ(processed_, planned_);
  EXPECT_EQ(finished_, expected_campaigns);
  EXPECT_EQ(failed_, 0U);
  EXPECT_EQ(timeouts_, 0U);
}

void EnduranceMonitor::Report(bool final) {
  const auto now = Clock::now();

  if (!final && now - last_report_ < kReportInterval) {
    return;
  }

  const double elapsed = std::chrono::duration<double>(now - start_).count();

  const double interval =
      std::chrono::duration<double>(now - last_report_).count();

  const auto memory = ReadMemoryMiB();

  if (memory) {
    peak_memory_ = std::max(peak_memory_.value_or(0.0), *memory);
  }

  const double progress =
      100.0 * static_cast<double>(processed_) / static_cast<double>(planned_);

  std::ostringstream output;

  output << std::fixed << std::setprecision(2);

  if (!final) {
    const double fps =
        interval > 0.0 ? static_cast<double>(processed_ - previous_) / interval
                       : 0.0;

    output << std::setw(12) << elapsed << std::setw(12) << campaigns_
           << std::setw(12) << processed_ << std::setw(12) << progress
           << std::setw(12) << random_negative_ << std::setw(10) << failed_
           << std::setw(10) << timeouts_
           << std::setw(10) << fps << std::setw(12) << FormatValue(memory)
           << '\n';
  } else {
    const double throughput =
        elapsed > 0.0 ? static_cast<double>(processed_) / elapsed : 0.0;

    std::optional<double> average_response;
    std::optional<double> maximum_response;

    if (timed_ > 0) {
      average_response = total_ms_ / static_cast<double>(timed_);

      maximum_response = max_ms_;
    }

    output << "\n========== ENDURANCE SUMMARY ==========\n"
           << "Elapsed time:          " << elapsed << " s\n"
           << "Campaigns started:     " << campaigns_ << '\n'
           << "Campaigns finished:    " << finished_ << '\n'
           << "Planned frames:        " << planned_ << '\n'
           << "Processed frames:      " << processed_ << '\n'
           << "Successful TX:         " << successful_ << '\n'
           << "Random negative TX:    " << random_negative_ << '\n'
           << "Unexpected errors:     " << failed_ << '\n'
           << "Timeouts:              " << timeouts_ << '\n'
           << "Completion:            " << progress << "%\n"
           << "Average throughput:    " << throughput << " frames/s\n"
           << "Average response time: " << FormatValue(average_response)
           << " ms\n"
           << "Maximum response time: " << FormatValue(maximum_response)
           << " ms\n"
           << "Initial memory:        " << FormatValue(initial_memory_)
           << " MiB\n"
           << "Final memory:          " << FormatValue(memory) << " MiB\n"
           << "Peak sampled memory:   " << FormatValue(peak_memory_) << " MiB\n"
           << "=======================================\n";
  }

  std::cout << output.str() << std::flush;

  previous_ = processed_;
  last_report_ = now;
}

}  // namespace
}  // namespace controller
}  // namespace stfuzz
