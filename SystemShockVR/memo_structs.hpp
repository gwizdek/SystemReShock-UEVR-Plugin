#pragma once
#include "uevr/API.hpp"
#include <windows.h>
#include <Xinput.h>

using namespace uevr;

template<class T>
struct MemoProperty
{
    T value;
    T prev_value;

    MemoProperty(T _value, T _prev_value) {
        value = _value;
        prev_value = _prev_value;
    }

    T get() {
        return value;
    }

    void reset(T new_value) {
        prev_value = new_value;
        value = new_value;
    }

    bool has_changed() {
        return value != prev_value;
    }

    void set_value(T new_value) {
        prev_value = value;
        value = new_value;
    }

    // consumes the value change so has_changed() won't return true when called downstream
    void consume() {
        prev_value = value;
    }

    // makes has_changed() return true until the next set_value() or consume(), even when the
    // value stays the same. no_value is a value the property never really has, such as an
    // "undefined" state; while the current value equals it, nothing changes.
    void force_change(T no_value) {
        prev_value = no_value;
    }

    bool matches_any(std::vector<T> searched_values) {
        return std::find(searched_values.begin(), searched_values.end(), value) != std::end(searched_values);
    }

    bool matches_none(std::vector<T> searched_values) {
        return std::find(searched_values.begin(), searched_values.end(), value) == std::end(searched_values);
    }
};

// helper struct for boolean variables
struct MemoBoolean : public MemoProperty<bool>
{
    MemoBoolean(bool init_value) : MemoProperty<bool>(init_value, init_value) {}

    bool enabled() {
        return MemoProperty::has_changed() && MemoProperty::value;
    }

    bool disabled() {
        return MemoProperty::has_changed() && !MemoProperty::value;
    }
};


struct MemoInput : public MemoProperty<bool>
{
    WORD wButton;
    bool m_logging{ false };
    // button name for logging purpose
    std::string m_btn_name{ "UNDEFINED BTN" };

    MemoInput(WORD _wButton, std::string btn_name)
        : MemoProperty<bool>(false, false) {
        wButton = _wButton;
        m_btn_name = btn_name;
    }

    void set_logging(bool enabled) {
        m_logging = enabled;
    }

    void set_source(WORD _wButton) {
        wButton = _wButton;
        value = false;
        prev_value = false;
    }

    void set_state(XINPUT_STATE* state) {
        MemoProperty::set_value(state->Gamepad.wButtons & wButton);
    }

    void set_and_mute_state(XINPUT_STATE* state) {
        MemoProperty::set_value(state->Gamepad.wButtons & wButton);
        mute_state(state);
    }

    bool is_held() {
        if (!MemoProperty::has_changed() && MemoProperty::value) {
#ifdef _VR_PLUGIN_INPUT_LOGGING
            API::get()->log_info("### Button [%s] is held", m_btn_name);
#endif
            return true;
        }
        else {
            return false;
        }
    }

    bool is_pressed() {
        if (MemoProperty::has_changed() && MemoProperty::value) {
#ifdef _VR_PLUGIN_INPUT_LOGGING
            API::get()->log_info("### Button [%s] pressed", m_btn_name);
#endif
            return true;
        }
        else {
            return false;
        }
    }

    bool is_released() {
        if (MemoProperty::has_changed() && !MemoProperty::value) {
#ifdef _VR_PLUGIN_INPUT_LOGGING
            API::get()->log_info("### Button [%s] released", m_btn_name);
#endif
            return true;
        }
        else {
            return false;
        }
    }

    void mute_state(XINPUT_STATE* state) {
        if (m_logging) {
            API::get()->log_info("### Button [%s] state muted", m_btn_name);
        }
        state->Gamepad.wButtons &= ~wButton;
    }

    void force_state(XINPUT_STATE* state) {
        if (m_logging) {
            API::get()->log_info("### Button [%s] state forced", m_btn_name);
        }
        state->Gamepad.wButtons |= wButton;
    }

    void when_pressed_send(XINPUT_STATE* state, WORD _wButton) {
        if (is_pressed()) {
#ifdef _VR_PLUGIN_INPUT_LOGGING
            API::get()->log_info("### Button [%s] sending different state", m_btn_name);
#endif
            state->Gamepad.wButtons |= _wButton;
        }
    }

    void when_held_send(XINPUT_STATE* state, WORD _wButton) {
        if (is_held()) {
#ifdef _VR_PLUGIN_INPUT_LOGGING
            API::get()->log_info("### Button [%s] sending different state", m_btn_name);
#endif
            state->Gamepad.wButtons |= _wButton;
        }
    }
};


struct MemoDualInput : public MemoInput
{
    // is used as a timer to check long vs short presses
    std::chrono::steady_clock::time_point press_time;

    float m_min_long_press_duration{ 0.5f };

    bool is_counting{ false };
    float press_duration{ 0.f };

    bool short_pressed{ false }, long_pressed{ false };

    MemoDualInput(WORD _wButton, std::string btn_name)
        : MemoInput(_wButton, btn_name) {
    }

    void set_and_mute_state(XINPUT_STATE* state) {
        MemoDualInput::set_state(state);
        MemoInput::mute_state(state);
    }

    void add_delta(float delta) {
        if (MemoInput::is_held() && is_counting) {
            //API::get()->log_info("Adding delta | %f | %f", delta, press_duration);
            press_duration += delta;
        }
    }

    void set_state(XINPUT_STATE* state) {
        MemoInput::set_state(state);

        // button pressed down so check if it's a long press
        if (MemoInput::is_held() && is_counting) {
            if (press_duration >= m_min_long_press_duration) {
                short_pressed = false;
                long_pressed = true;
                return;
            }
            else {
                long_pressed = false;
            }
        }

        if (MemoProperty::has_changed()) {
            // pressed
            if (MemoProperty::value) {
#ifdef _VR_PLUGIN_INPUT_LOGGING
                API::get()->log_info("### Dual Button [%s] pressed", m_btn_name);
#endif
                // store press time
                press_duration = 0.f;
                short_pressed = false;
                long_pressed = false;
                is_counting = true;
            }
            // released
            else {
                // button up, so check if it's a short press
                if (press_duration < m_min_long_press_duration && is_counting) {
#ifdef _VR_PLUGIN_INPUT_LOGGING
                    API::get()->log_info("### Dual Button [%s] released", m_btn_name);
#endif
                    // reset timer
                    press_duration = 0.f;
                    is_counting = false;
                    long_pressed = false;
                    short_pressed = true;
                }
            }
        }
    }

    void reset() {
        press_duration = 0.f;
        is_counting = false;
        short_pressed = false;
        long_pressed = false;
    }

    bool is_short_pressed() {
        if (short_pressed) {
#ifdef _VR_PLUGIN_INPUT_LOGGING
            API::get()->log_info("### Dual Button [%s] short pressed", m_btn_name);
#endif
            reset();
            return true;
        }
        return false;
    }

    bool is_long_pressed(float duration) {
        if (long_pressed && press_duration >= duration) {
#ifdef _VR_PLUGIN_INPUT_LOGGING
            API::get()->log_info("### Dual Button [%s] long pressed", m_btn_name);
#endif
            reset();
            return true;
        }
        return false;
    }
};

struct MemoTriggerInput : public MemoProperty<bool>
{
    bool m_right_trigger;
    BYTE m_raw_value{ 0 };
    BYTE m_pressed_treshold;
    BYTE m_released_treshold;
    bool m_logging{ false };
    // button name for logging purpose
    std::string m_btn_name;

    MemoTriggerInput(bool right_trigger, BYTE pressed_treshold, BYTE released_treshold)
        : MemoProperty<bool>(false, false) {
        m_right_trigger = right_trigger;
        m_btn_name = m_right_trigger ? "RIGHT TRIGGER" : "LEFT TRIGGER";
        if (m_pressed_treshold > m_released_treshold) {
            m_pressed_treshold = pressed_treshold;
            m_released_treshold = released_treshold;
        }
        // fallback
        else {
            m_pressed_treshold = 200;
            m_released_treshold = 100;
        }
    }

    void set_logging(bool enabled) {
        m_logging = enabled;
    }

    void set_state(XINPUT_STATE* state) {
        m_raw_value = m_right_trigger ? state->Gamepad.bRightTrigger : state->Gamepad.bLeftTrigger;

        if (!value) {
            MemoProperty::set_value(
                m_right_trigger ? state->Gamepad.bRightTrigger > m_pressed_treshold : state->Gamepad.bLeftTrigger > m_pressed_treshold
            );
        }
        else {
            MemoProperty::set_value(
                m_right_trigger ? state->Gamepad.bRightTrigger > m_released_treshold : state->Gamepad.bLeftTrigger > m_released_treshold
            );
        }
    }

    void set_and_mute_state(XINPUT_STATE* state) {
        MemoTriggerInput::set_state(state);
        mute_state(state);
    }

    BYTE raw_value() {
        return m_raw_value;
    }

    bool is_held() {
        if (!MemoProperty::has_changed() && MemoProperty::value) {
#ifdef _VR_PLUGIN_INPUT_LOGGING
            //API::get()->log_info("### Trigger [%s] is held", m_btn_name);
#endif
            return true;
        }
        else {
            return false;
        }
    }

    bool is_pressed() {
        if (MemoProperty::has_changed() && MemoProperty::value) {
#ifdef _VR_PLUGIN_INPUT_LOGGING
            API::get()->log_info("### Trigger [%s] pressed", m_btn_name);
#endif
            return true;
        }
        else {
            return false;
        }
    }

    bool is_released() {
        if (MemoProperty::has_changed() && !MemoProperty::value) {
#ifdef _VR_PLUGIN_INPUT_LOGGING
            API::get()->log_info("### Trigger [%s] released", m_btn_name);
#endif
            return true;
        }
        else {
            return false;
        }
    }

    void mute_state(XINPUT_STATE* state) {
        if (m_logging) {
            API::get()->log_info("### Trigger [%s] state muted", m_btn_name);
        }
        if (m_right_trigger) {
            state->Gamepad.bRightTrigger = 0;
        }
        else {
            state->Gamepad.bLeftTrigger = 0;
        }
    }

    void force_state(XINPUT_STATE* state) {
        if (m_logging) {
            API::get()->log_info("### Trigger [%s] state forced", m_btn_name);
        }
        if (m_right_trigger) {
            state->Gamepad.bRightTrigger = 255;
        }
        else {
            state->Gamepad.bLeftTrigger = 255;
        }
    }

    void when_pressed_send(XINPUT_STATE* state, WORD _wButton) {
        if (is_pressed()) {
#ifdef _VR_PLUGIN_INPUT_LOGGING
            API::get()->log_info("### Trigger [%s] sending different state on pressed", m_btn_name);
#endif
            state->Gamepad.wButtons |= _wButton;
        }
    }

    void when_held_send(XINPUT_STATE* state, WORD _wButton) {
        if (is_held()) {
#ifdef _VR_PLUGIN_INPUT_LOGGING
            API::get()->log_info("### Trigger [%s] sending different state", m_btn_name);
#endif
            state->Gamepad.wButtons |= _wButton;
        }
    }
};
