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

static void verify_contacts(const SimParams& params) {
    InputActions input;
    input.configure_touch(true, false);
    auto finger = [&](Uint32 type, SDL_FingerID id, int x, int y) {
        SDL_Event e{};
        e.type = type;
        e.tfinger.fingerID = id;
        e.tfinger.x = x / 1024.f;
        e.tfinger.y = y / 1024.f;
        input.handle_event(e, 0, 1024, 1024, params);
    };
    auto expect = [&](double steer, double throttle, bool sprint) {
        const auto in = input.sample(0, 0, params);
        if (std::abs(in.steering - steer) > 1e-10 ||
            std::abs(in.gas_pressure.value_or(-1.) - throttle) > 1e-10 || in.sprint != sprint ||
            in.brake_pressure.value_or(-1.) != 0.)
            throw std::runtime_error("Touch axes / finger ownership divergence");
    };
    finger(SDL_EVENT_FINGER_DOWN, 1, 150, 800);
    finger(SDL_EVENT_FINGER_MOTION, 1, 158, 792);
    expect(0, 0, false);
    finger(SDL_EVENT_FINGER_MOTION, 1, 172, 782);
    expect(.5, .5, false);
    finger(SDL_EVENT_FINGER_DOWN, 2, 900, 800);
    expect(.5, 1, true);
    finger(SDL_EVENT_FINGER_CANCELED, 2, 900, 800);
    expect(.5, .5, false);
    finger(SDL_EVENT_FINGER_DOWN, 2, 900, 800);
    finger(SDL_EVENT_FINGER_CANCELED, 1, 172, 782);
    expect(0, 1, true);
    finger(SDL_EVENT_FINGER_UP, 2, 900, 800);
    expect(0, 0, false);
}

static void resize(const SimParams& params) {
    for (const auto& [w,h] : {std::pair{414,896},std::pair{896,414},std::pair{1366,1024}}) {
        for (RideSizes sizes : {RideSizes{50,50,50}, RideSizes{150,300,150}}) {
            InputActions input;
            input.resize_controls(sizes);
            const auto scale=sizes.scale(w,h);
            for(bool swapped:{false,true}) {
                input.configure_touch(false,swapped);
                const TouchLayout layout(w/scale,h/scale,swapped,false,sizes);
                auto touch=[&](SDL_EventType type,int id,float x,float y) {
                    SDL_Event e{};
                    e.type=type;
                    e.tfinger.touchID=1;
                    e.tfinger.fingerID=id;
                    e.tfinger.x=x*scale/w;
                    e.tfinger.y=y*scale/h;
                    input.handle_event(e,0,w,h,params);
                };
                touch(SDL_EVENT_FINGER_DOWN,1,layout.gas.cx(),layout.gas.cy());
                touch(SDL_EVENT_FINGER_DOWN,2,layout.right.cx(),layout.right.cy());
                if (!input.touch().gas || input.touch().direction!=1)
                    throw std::runtime_error("resized pedal and steering disagree with the HUD");
                input.configure_touch(true,swapped);
                const TouchLayout stick(w/scale,h/scale,swapped,true,sizes);
                touch(SDL_EVENT_FINGER_DOWN,1,stick.stick.cx(),stick.stick.cy());
                touch(SDL_EVENT_FINGER_MOTION,1,stick.stick.cx()+22*sizes.stick_travel()/scale,stick.stick.cy());
                if (std::abs(input.touch().direction-.5)>.0001 || input.touch().gas)
                    throw std::runtime_error("scaled stick travel or stale pedal");
            }
        }
    }
}

int main(int argc, char** argv) {
    try {
        if (argc != 3) throw std::runtime_error("Expected params.json and contacts.jsonl");
        const auto params = load_sim_params(argv[1]);
        const auto rows = parse_jsonl_file(argv[2]);
        if (!SDL_Init(SDL_INIT_EVENTS)) throw std::runtime_error(SDL_GetError());
        verify(params, rows, 1);
        verify(params, rows, 6);
        verify_contacts(params);
        resize(params);
        SDL_Quit();
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << "\n";
        SDL_Quit();
        return 1;
    }
}
