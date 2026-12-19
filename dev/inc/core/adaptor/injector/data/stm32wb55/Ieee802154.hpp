/**
 * @file Ieee802154.hpp
 * @brief IEEE 802.15.4 defaults for the STM32WB55.
 */

#pragma once

#include <array>

#include "core/adaptor/injector/data/Entry.hpp"

namespace stfuzz {
namespace core {
namespace adaptor {
namespace data {
namespace stm32wb55 {
namespace ieee802154 {

/**
 * @brief Radio defaults.
 *
 * - `default_channel`: Channel used until changed (valid range 11-26 in the
 *   2.4 GHz band).
 * - `max_payload_size`: Maximum PHY payload in bytes (aMaxPHYPacketSize).
 */
inline constexpr std::array kEntries{
    Entry{"default_channel", "20"},
    Entry{"max_payload_size", "127"},
    Entry{"fb_timeout_ms", "3000"},
    Entry{"fb_result", "Result:[<>]"},
    Entry{"fb_last_tx_result", "Last Tx result ..............: [<>]"},
    Entry{"fb_tx_timeout", "Nb of TX timeout ............: [<>]"},
    Entry{"fb_tx_complete", "Nb of TX complete ...........: [<>]"},
    Entry{"fb_tx_complete_failed", "Nb of TX complete but FAILED : [<>]"},
};

}  // namespace ieee802154
}  // namespace stm32wb55
}  // namespace data
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
