#include "RegressionEvaluator.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <iostream>
#include <string>

namespace stfuzz {
namespace controller {
namespace {

std::string EvaluateResult(const RegressionCase& test_case,
                           const TestInfo& result) {
  if (result.frame != test_case.command) {
    return "FRAME_MISMATCH";
  }

  if (result.status != "Response") {
    return result.status;
  }

  const auto matches = [&](const char* key, const char* expected,
                           bool required = true) {
    const auto entry = result.feedback.find(key);

    return entry == result.feedback.end() ? !required
                                          : entry->second == expected;
  };

  const bool tx_ok =
      matches("fb_result", "0") &&
      matches("fb_last_tx_result", "0x00") &&
      matches("fb_tx_complete", "1") &&
      matches("fb_tx_timeout", "0", false) &&
      matches("fb_tx_complete_failed", "0", false);

  return tx_ok ? "TX_SUCCESS" : "TX_NOT_CONFIRMED";
}

}  // namespace

void ReportResults(const std::vector<RegressionCase>& cases,
                   const std::vector<TestInfo>& results) {
  std::vector<const TestInfo*> by_number(cases.size(), nullptr);

  std::size_t position = 0;

  EXPECT_EQ(results.size(), cases.size());

  for (const auto& result : results) {
    ++position;

    EXPECT_EQ(result.number, position);

    if (result.number == 0 || result.number > cases.size()) {
      ADD_FAILURE() << "Invalid result number: " << result.number;
      continue;
    }

    auto& slot = by_number[static_cast<std::size_t>(result.number - 1)];

    if (slot != nullptr) {
      ADD_FAILURE() << "Duplicate result number: " << result.number;
      continue;
    }

    slot = &result;
  }

  std::size_t passed = 0;
  std::size_t failed = 0;
  std::size_t missing = 0;

  std::cout << "\n========== Regression Results ==========\n"
            << "Case | Expected | Actual | Verdict\n";

  for (std::size_t i = 0; i < cases.size(); ++i) {
    const auto& test_case = cases[i];
    const auto* result = by_number[i];

    SCOPED_TRACE(test_case.id);

    if (result == nullptr) {
      ++missing;

      ADD_FAILURE() << "No result returned for regression case";

      std::cout << test_case.id << " | " << test_case.expected
                << " | NO_RESULT | FAIL\n";

      continue;
    }

    const auto actual = EvaluateResult(test_case, *result);
    const bool ok = actual == test_case.expected;

    if (ok) {
      ++passed;
    } else {
      ++failed;
    }

    EXPECT_EQ(actual, test_case.expected)
        << ::testing::PrintToString(result->feedback);

    std::cout << test_case.id << " | " << test_case.expected
              << " | " << actual << " | "
              << (ok ? "PASS" : "FAIL") << '\n';
  }

  std::cout << "\n========== Regression Summary ==========\n"
            << "Total:           " << cases.size() << '\n'
            << "Passed:          " << passed << '\n'
            << "Failed:          " << failed << '\n'
            << "Missing results: " << missing << '\n'
            << "Overall:         "
            << (::testing::Test::HasFailure() ? "FAILED" : "PASSED")
            << "\n========================================\n";
}

}  // namespace controller
}  // namespace stfuzz
