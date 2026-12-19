#include "CorpusLoader.hpp"

#include <cstddef>
#include <sstream>
#include <unordered_set>
#include <utility>

namespace stfuzz {
namespace controller {
namespace {

std::string Trim(const std::string& text) {
  const auto first = text.find_first_not_of(" \t\r\n");

  if (first == std::string::npos) {
    return {};
  }

  const auto last = text.find_last_not_of(" \t\r\n");

  return text.substr(first, last - first + 1);
}

}  // namespace

::testing::AssertionResult LoadCorpus(std::istream& input,
                                      std::vector<RegressionCase>& cases) {
  std::unordered_set<std::string> ids;
  std::vector<RegressionCase> loaded;
  std::string line;
  std::size_t line_number = 0;

  while (std::getline(input, line)) {
    ++line_number;

    if (Trim(line).empty()) {
      continue;
    }

    std::istringstream row(line);
    RegressionCase test_case;

    if (!std::getline(row, test_case.id, '|') ||
        !std::getline(row, test_case.expected, '|') ||
        !std::getline(row, test_case.command)) {
      return ::testing::AssertionFailure()
             << "Invalid corpus format at line " << line_number;
    }

    test_case.id = Trim(test_case.id);
    test_case.expected = Trim(test_case.expected);
    test_case.command = Trim(test_case.command);

    if (test_case.id.empty() || test_case.expected.empty() ||
        test_case.command.empty()) {
      return ::testing::AssertionFailure()
             << "Missing corpus field at line " << line_number;
    }

    if (test_case.command.find_first_of("|\r") != std::string::npos) {
      return ::testing::AssertionFailure()
             << "Invalid command at line " << line_number;
    }

    if (test_case.expected != "TX_SUCCESS") {
      return ::testing::AssertionFailure()
             << "Unsupported expected outcome at line " << line_number;
    }

    if (!ids.insert(test_case.id).second) {
      return ::testing::AssertionFailure()
             << "Duplicate regression ID: " << test_case.id;
    }

    loaded.push_back(std::move(test_case));
  }

  if (input.bad() || !input.eof()) {
    return ::testing::AssertionFailure() << "Failed to read corpus";
  }

  if (loaded.empty()) {
    return ::testing::AssertionFailure() << "Regression corpus is empty";
  }

  cases = std::move(loaded);

  return ::testing::AssertionSuccess();
}

}  // namespace controller
}  // namespace stfuzz
