#pragma once

#include <cstddef>
#include <iterator>
#include <limits>
#include <list>
#include <stdexcept>

#include "lob/order.hpp"
#include "lob/price.hpp"
#include "lob/quantity.hpp"

namespace lob {

// All resting orders that share a single price, held in first-in-first-out
// (time priority) order: the oldest order is at the front and has the highest
// priority. The order book guarantees that orders are appended in
// non-decreasing sequence order, so back-insertion preserves time priority.
//
// This type stores and reports orders, fills the front (oldest) order for the
// matching engine, and removes an arbitrary order by id for cancellation.
class PriceLevel {
public:
    explicit PriceLevel(Price price) noexcept : price_(price) {}

    Price price() const noexcept { return price_; }
    bool empty() const noexcept { return orders_.empty(); }
    std::size_t order_count() const noexcept { return orders_.size(); }

    // Aggregate remaining quantity resting at this level. If the true sum does
    // not fit in a Quantity, reports the largest Quantity.
    Quantity total_quantity() const noexcept {
        return total_carry_ == 0 ? total_quantity_
                                 : Quantity{std::numeric_limits<Quantity::rep>::max()};
    }

    // The oldest order at this level (highest time priority).
    // Precondition: !empty().
    const Order& front() const { return orders_.front(); }

    // All resting orders in priority order (oldest first).
    const std::list<Order>& orders() const noexcept { return orders_; }

    // Appends an order to the back of the FIFO queue.
    void add(const Order& order) {
        append(order);
    }

    // Outcome of reducing the front order.
    struct ReduceResult {
        bool order_completed = false;   // front order was fully filled & removed
        OrderId completed_id{};         // its id, valid iff order_completed
    };

    // Fills the front (oldest) order by `quantity`, updating the level's
    // aggregate quantity. If that order becomes fully filled it is popped and
    // its id is reported so callers can drop it from any index.
    // Precondition: !empty() and quantity <= front().remaining_quantity().
    ReduceResult reduce_front(Quantity quantity) {
        Order& head = orders_.front();
        subtract_total(quantity);
        head.fill(quantity);
        if (head.is_filled()) {
            const OrderId id = head.id();
            orders_.pop_front();
            return {true, id};
        }
        return {false, OrderId{}};
    }

    // Removes the order with `id` (a cancellation), subtracting its remaining
    // quantity from the level's aggregate. Returns that removed remaining
    // quantity on success. The relative FIFO order — and therefore the time
    // priority and sequence numbers — of every other order is preserved.
    // Throws std::logic_error if the id is not present at this level.
    Quantity remove(OrderId id) {
        for (auto it = orders_.begin(); it != orders_.end(); ++it) {
            if (it->id() == id) {
                return remove(it);
            }
        }
        throw std::logic_error("PriceLevel::remove: order id not at this level");
    }

private:
    using OrderIterator = std::list<Order>::iterator;

    OrderIterator append(const Order& order) {
        orders_.push_back(order);
        add_total(order.remaining_quantity());
        return std::prev(orders_.end());
    }

    Quantity remove(OrderIterator order) {
        const Quantity removed = order->remaining_quantity();
        subtract_total(removed);
        orders_.erase(order);
        return removed;
    }

    void add_total(Quantity quantity) noexcept {
        total_quantity_ = total_quantity_ + quantity;
        if (total_quantity_ < quantity) {
            ++total_carry_;
        }
    }

    void subtract_total(Quantity quantity) noexcept {
        if (total_quantity_ < quantity) {
            --total_carry_;
        }
        total_quantity_ = total_quantity_ - quantity;
    }

    friend class OrderBook;

    Price price_;
    std::list<Order> orders_;
    Quantity total_quantity_{};      // true sum modulo 2^64
    std::size_t total_carry_ = 0;    // how many times 2^64 the true sum holds
};

}  // namespace lob
