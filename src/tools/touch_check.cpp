#include "core/json.hpp"
#include "platform/input_actions.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace forzero;

static void verify(const SimParams& params, const std::vector<JsonValue>& rows, int batch) {
    InputActions input;
    size_t next = 0;
    int ticks = 0, events = 0;
    double worst = 0;
    for (const auto& row : rows) {
        if (row.at("type").as_string() != "sample") continue;
        const double ms = row.at("time").as_number();
        // Render at 120 or 20 Hz. Queue everything received in a frame before its first physics tick.
        if (ticks % batch == 0) {
            const double end = (ticks + batch) * params.clock.step_ms;
            while (next < rows.size() && rows[next].at("time").as_number() <= end + .0001) {
                const auto& event = rows[next++];
                const auto& kind = event.at("type").as_string();
                if (kind == "sample") continue;
                SDL_Event e{};
                if (kind == "down") e.type = SDL_EVENT_FINGER_DOWN;
                else if (kind == "move") e.type = SDL_EVENT_FINGER_MOTION;
                else if (kind == "up") e.type = SDL_EVENT_FINGER_UP;
                else if (kind == "cancel") e.type = SDL_EVENT_FINGER_CANCELED;
                else throw std::runtime_error("Unknown input event");
                e.tfinger.touchID = 1;
                e.tfinger.fingerID = event.at("id").as_int();
                e.tfinger.x = event.at("x").as_number() / 1280.;
                e.tfinger.y = event.at("y").as_number() / 720.;
                input.handle_event(e, event.at("time").as_number(), 1280, 720, params);
                ++events;
            }
        }
        const auto in = input.sample(ms, ++ticks, params);
        auto compare = [&](const char* field, double actual) {
            const auto& v = row.at(field);
            const double expected = v.is_bool() ? v.as_bool() : v.as_number();
            const auto error = std::abs(expected - actual);
            if (!std::isfinite(error) || error > 1e-12) {
                std::cerr.precision(17);
                std::cerr << "tick=" << ticks << " case=" << row.at("case").as_string()
                          << " field=" << field << " expected=" << expected << " actual=" << actual
                          << " error=" << error << "\n";
                throw std::runtime_error("First touch divergence");
            }
            worst = std::max(worst, error);
        };
        compare("time", ticks * params.clock.step_ms);
        compare("steering", in.steering);
        compare("gas", in.gas);
        compare("gasPressure", in.gas_pressure.value());
        compare("brake", in.brake);
        compare("brakePressure", in.brake_pressure.value());
        compare("brakePress", in.brake_press.value());
        compare("digitalBrake", in.digital_brake);
        compare("sprint", in.sprint);
        compare("left", in.left);
        compare("right", in.right);
    }
    if (events != 48 || ticks != 300 || next != rows.size())
        throw std::runtime_error("Incomplete touch reference");
    std::cout << "[PASS] touch batch=" << batch << " events=" << events << " ticks=" << ticks
              << " maxError=" << worst << "\n";
}

int main(int argc, char** argv) {
    try {
        if (argc != 3) throw std::runtime_error("Expected params.json and contacts.jsonl");
        const auto params = load_sim_params(argv[1]);
        const auto rows = parse_jsonl_file(argv[2]);
        if (!SDL_Init(SDL_INIT_EVENTS)) throw std::runtime_error(SDL_GetError());
        verify(params, rows, 1);
        verify(params, rows, 6);
        SDL_Quit();
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << "\n";
        SDL_Quit();
        return 1;
    }
}
