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
};

}  // namespace ieee802154
}  // namespace stm32wb55
}  // namespace data
}  // namespace adaptor
}  // namespace core
}  // namespace stfuzz
