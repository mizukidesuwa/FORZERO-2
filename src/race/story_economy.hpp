#pragma once
#include "core/json.hpp"
#include "race/journey_page.hpp"
#include "sim/bike_build.hpp"
#include <optional>

namespace forzero::story_economy {
using J = JsonValue;

bool amount(const J& value);
bool enabled(const J& book);
void validate(const J& book);
void init(const J& book, J& state);
void restore(const J& book, const J& state);
int balance(const J& state);

// row must be the actual node, option, reply or branch inside book.
// A previously charged row can be replayed without charging again.
bool allowed(const J& book, const J& state, const J& row);
std::string detail(const J& book, const J& state, const J& row);
bool apply(const J& book, J& state, const J& row);

struct Equipment {
    VehicleId vehicle;
    BikeParts parts;
};
std::optional<Equipment> equipped(const J& state);
JourneyPage page(const J& book, const J& state, bool ledger);
bool choose(const J& book, J& state, const std::string& id);
}
