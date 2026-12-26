#include <ostream>

#include <doctest/doctest.h>

#include <cstdint>
#include <type_traits>

#include "lob/types.hpp"
#include "lob/version.hpp"

using namespace lob;

static_assert(kVersionMajor == 1);
static_assert(kVersionMinor == 0);
static_assert(kVersionPatch == 0);
static_assert(kVersionString == "1.0.0");

static_assert(std::is_enum_v<OrderId>);
static_assert(std::is_same_v<std::underlying_type_t<OrderId>, std::uint64_t>);
static_assert(!std::is_convertible_v<OrderId, std::uint64_t>);
static_assert(!std::is_convertible_v<std::uint64_t, OrderId>);

static_assert(std::is_enum_v<Sequence>);
static_assert(std::is_same_v<std::underlying_type_t<Sequence>, std::uint64_t>);
static_assert(!std::is_convertible_v<Sequence, std::uint64_t>);
static_assert(!std::is_convertible_v<std::uint64_t, Sequence>);

static_assert(!std::is_same_v<OrderId, Sequence>);

TEST_CASE("Side renders to a readable string") {
    CHECK(to_string(Side::Buy) == "Buy");
    CHECK(to_string(Side::Sell) == "Sell");
}

TEST_CASE("OrderType renders to a readable string") {
    CHECK(to_string(OrderType::Limit) == "Limit");
    CHECK(to_string(OrderType::Market) == "Market");
}
