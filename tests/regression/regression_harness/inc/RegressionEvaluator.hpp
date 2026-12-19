#pragma once

#include <vector>

#include "CorpusLoader.hpp"
#include "core/main_controller/MainController.hpp"

namespace stfuzz {
namespace controller {

void ReportResults(
    const std::vector<RegressionCase>& cases,
    const std::vector<TestInfo>& results);

}  // namespace controller
}  // namespace stfuzz