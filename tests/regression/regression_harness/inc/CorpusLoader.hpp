#pragma once

#include <gtest/gtest.h>

#include <istream>
#include <string>
#include <vector>

namespace stfuzz {
namespace controller {

struct RegressionCase {
  std::string id;
  std::string expected;
  std::string command;
};

::testing::AssertionResult LoadCorpus(
    std::istream& input, std::vector<RegressionCase>& cases);

}  // namespace controller
}  // namespace stfuzz
