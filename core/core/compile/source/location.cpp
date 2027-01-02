#include "./location.hpp"

pepp::tc::support::Location::Location(u32 r, u32 c) : row(r), column(c) {}

bool pepp::tc::support::Location::valid() const { return row != INVALID && column != INVALID; }

pepp::tc::support::LocationInterval::LocationInterval(Location point) : Interval<Location>(point) {}

pepp::tc::support::LocationInterval::LocationInterval(Location lower, Location upper)
    : Interval<Location>(lower, upper) {}

bool pepp::tc::support::LocationInterval::valid() const { return this->lower().valid() && this->upper().valid(); }
