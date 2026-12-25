#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <set>
#include <vector>

#include "lob/book_snapshot.hpp"
#include "lob/matching_engine.hpp"

using namespace lob;

namespace {

// A deliberately slow order book used as the source of truth: every resting
// order sits in one vector in arrival order, and matching scans all of it.
class ReferenceBook {
public:
    SubmitResult submit(Order taker) {
        SubmitResult result;
        result.order_id = taker.id();
        const bool market = taker.type() == OrderType::Market;
        while (!taker.is_filled()) {
            const auto maker = best_against(taker.side());
            if (maker == resting_.end() ||
                (!market && ranks_ahead(taker.side(), maker->price(), taker.price()))) {
                break;
            }
            const Quantity traded =
                std::min(taker.remaining_quantity(), maker->remaining_quantity());
            result.trades.push_back(Trade{maker->id(), taker.id(), maker->price(), traded,
                                          maker->sequence(), taker.sequence()});
            result.filled_quantity = result.filled_quantity + traded;
            taker.fill(traded);
            maker->fill(traded);
            if (maker->is_filled()) {
                filled_.insert(maker->id());
                resting_.erase(maker);
            }
        }
        result.remaining_quantity = taker.remaining_quantity();
        result.resting = !market && !taker.is_filled();
        if (result.resting) {
            resting_.push_back(taker);
        }
        return result;
    }

    CancelResult cancel(OrderId id) {
        const auto it = find(id);
        if (it == resting_.end()) {
            return {id, filled_.contains(id) ? CancelStatus::AlreadyFilled
                                             : CancelStatus::NotFound, Quantity{}};
        }
        const Quantity removed = it->remaining_quantity();
        resting_.erase(it);
        return {id, CancelStatus::Cancelled, removed};
    }

    bool is_resting(OrderId id) { return find(id) != resting_.end(); }

    BookSnapshot snapshot() const {
        return BookSnapshot{side(Side::Buy), side(Side::Sell)};
    }

private:
    // True if price a is more aggressive than price b for orders on `side`.
    static bool ranks_ahead(Side side, Price a, Price b) {
        return side == Side::Buy ? a > b : a < b;
    }

    std::vector<Order>::iterator find(OrderId id) {
        return std::find_if(resting_.begin(), resting_.end(),
                            [&](const Order& order) { return order.id() == id; });
    }

    std::vector<Order>::iterator best_against(Side taker) {
        auto best = resting_.end();
        for (auto it = resting_.begin(); it != resting_.end(); ++it) {
            if (it->side() != taker &&
                (best == resting_.end() ||
                 ranks_ahead(it->side(), it->price(), best->price()))) {
                best = it;
            }
        }
        return best;
    }

    std::vector<LevelSnapshot> side(Side wanted) const {
        constexpr std::uint64_t max = std::numeric_limits<std::uint64_t>::max();
        std::vector<LevelSnapshot> levels;
        for (const Order& order : resting_) {
            if (order.side() != wanted) {
                continue;
            }
            auto level = std::find_if(levels.begin(), levels.end(), [&](const auto& l) {
                return !ranks_ahead(wanted, l.price, order.price());
            });
            if (level == levels.end() || level->price != order.price()) {
                level = levels.insert(level, LevelSnapshot{order.price(), Quantity{}, {}});
            }
            const std::uint64_t left = order.remaining_quantity().value();
            const std::uint64_t total = level->total_quantity.value();
            level->total_quantity = Quantity{left > max - total ? max : total + left};
            level->orders.push_back({order.id(), order.remaining_quantity(), order.sequence()});
        }
        return levels;
    }

    std::vector<Order> resting_;
    std::set<OrderId> filled_;
};

}  // namespace

TEST_CASE("Random order flow matches a deliberately simple reference book") {
    std::size_t trades = 0;
    std::size_t cancels = 0;
    for (std::uint64_t seed = 1; seed <= 200; ++seed) {
        CAPTURE(seed);
        std::mt19937_64 rng(seed);
        MatchingEngine engine;
        ReferenceBook reference;
        std::vector<OrderId> seen{OrderId{1'000'000}};   // one id that never exists
        std::uint64_t next_id = 1;
        std::uint64_t last_step = 0;
        bool same = true;

        for (std::uint64_t step = 1; step <= 300 && same; ++step) {
            const OrderId old_id = seen[rng() % seen.size()];
            if (rng() % 4 == 0) {
                const CancelResult expected = reference.cancel(old_id);
                same = engine.cancel(old_id) == expected;
                cancels += expected.ok() ? 1 : 0;
            } else {
                // Sometimes reuse the id of an order that is no longer resting.
                const bool reuse = rng() % 10 == 0 && !reference.is_resting(old_id);
                const OrderId id = reuse ? old_id : OrderId{next_id++};
                const Side side = rng() % 2 == 0 ? Side::Buy : Side::Sell;
                const bool market = rng() % 7 == 0;
                const std::int64_t ticks = 95 + static_cast<std::int64_t>(rng() % 11);
                const std::uint64_t huge = std::numeric_limits<std::uint64_t>::max();
                const Quantity quantity{rng() % 20 == 0 ? huge - rng() % 3 : 1 + rng() % 20};
                const Order order(id, side, market ? OrderType::Market : OrderType::Limit,
                                  market ? Price{} : Price::from_ticks(ticks), quantity,
                                  Sequence{step});
                seen.push_back(id);

                const SubmitResult expected = reference.submit(order);
                const SubmitResult actual = engine.submit(order);
                same = actual.order_id == expected.order_id &&
                       actual.trades == expected.trades &&
                       actual.filled_quantity == expected.filled_quantity &&
                       actual.remaining_quantity == expected.remaining_quantity &&
                       actual.resting == expected.resting;
                trades += expected.trades.size();
            }
            same = same && BookSnapshot::of(engine.book()) == reference.snapshot();
            last_step = step;
        }
        CAPTURE(last_step);   // the first step that differed, when `same` is false
        CHECK(same);
    }
    // Guard against a generator change that stops exercising the engine.
    CHECK(trades > 10'000);
    CHECK(cancels > 1'000);
}
