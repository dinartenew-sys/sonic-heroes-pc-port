#include "port/input.hpp"

#include <cstddef>
#include <limits>
#include <type_traits>

#ifndef PORT_PAD_CLAMP_SOURCE
#error Define PORT_PAD_CLAMP_SOURCE as the pinned upstream src/dolphin/pad/Padclamp.c path
#endif

// Compile the complete unchanged C source behind one unique C-linkage symbol.
// Scope the scalar header's guards/macros; no Windows/CRT header enters here.
#pragma push_macro("TYPES_H")
#pragma push_macro("NULL")
#pragma push_macro("TRUE")
#pragma push_macro("FALSE")
#pragma push_macro("ASM")
#pragma push_macro("DECL_SECT")
#pragma push_macro("PAD_MAX_CONTROLLERS")
#pragma push_macro("PAD_ERR_NONE")
#pragma push_macro("PADClamp")
#undef TYPES_H
#undef NULL
#undef TRUE
#undef FALSE
#undef ASM
#undef DECL_SECT
#undef PAD_MAX_CONTROLLERS
#undef PAD_ERR_NONE
#undef PADClamp
#define PADClamp port_input_original_pad_clamp
#pragma warning(push)
// The unused circular variant narrows int/float/signed-byte values at lines
// 156/161/162. The exposed octagonal PADClamp path has explicit safe casts.
// Preserve that source; isolate its four C4244 diagnostics to this include.
#pragma warning(disable: 4244)
namespace port::input::original {
extern "C" {
#include PORT_PAD_CLAMP_SOURCE
}
} // namespace port::input::original
#pragma warning(pop)
#pragma pop_macro("PADClamp")
#pragma pop_macro("PAD_ERR_NONE")
#pragma pop_macro("PAD_MAX_CONTROLLERS")
#pragma pop_macro("DECL_SECT")
#pragma pop_macro("ASM")
#pragma pop_macro("FALSE")
#pragma pop_macro("TRUE")
#pragma pop_macro("NULL")
#pragma pop_macro("TYPES_H")

namespace port::input {
namespace {
static_assert(sizeof(void*) == 4, "First native input target is Win32");
static_assert(sizeof(original::s8) == 1 && sizeof(original::u8) == 1 && sizeof(original::u16) == 2);
static_assert(std::numeric_limits<original::s8>::min() == -128 && std::numeric_limits<original::s8>::max() == 127);
static_assert(std::is_standard_layout_v<PadStatus> && std::is_trivially_copyable_v<PadStatus>);
static_assert(std::is_standard_layout_v<original::PADStatus> && std::is_trivially_copyable_v<original::PADStatus>);
static_assert(sizeof(PadStatus) == 0x0c && alignof(PadStatus) == 2);
static_assert(sizeof(original::PADStatus) == 0x0c && alignof(original::PADStatus) == 2);
static_assert(offsetof(PadStatus, buttons) == 0 && offsetof(original::PADStatus, button) == 0);
static_assert(offsetof(PadStatus, stick_x) == 2 && offsetof(original::PADStatus, stickX) == 2);
static_assert(offsetof(PadStatus, stick_y) == 3 && offsetof(original::PADStatus, stickY) == 3);
static_assert(offsetof(PadStatus, substick_x) == 4 && offsetof(original::PADStatus, substickX) == 4);
static_assert(offsetof(PadStatus, substick_y) == 5 && offsetof(original::PADStatus, substickY) == 5);
static_assert(offsetof(PadStatus, trigger_left) == 6 && offsetof(original::PADStatus, triggerLeft) == 6);
static_assert(offsetof(PadStatus, trigger_right) == 7 && offsetof(original::PADStatus, triggerRight) == 7);
static_assert(offsetof(PadStatus, analog_a) == 8 && offsetof(original::PADStatus, analogA) == 8);
static_assert(offsetof(PadStatus, analog_b) == 9 && offsetof(original::PADStatus, analogB) == 9);
static_assert(offsetof(PadStatus, error) == 10 && offsetof(original::PADStatus, err) == 10);
static_assert(offsetof(PadStatus, reserved) == 11 && offsetof(original::PADStatus, pad) == 11);
static_assert(std::tuple_size_v<Pads> == 4);
} // namespace

Pads Normalize(const Pads& raw) noexcept {
    original::PADStatus native[4]{};
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const auto& value = raw[i];
        native[i] = {value.buttons, value.stick_x, value.stick_y, value.substick_x, value.substick_y,
                     value.trigger_left, value.trigger_right, value.analog_a, value.analog_b,
                     value.error, value.reserved};
    }
    original::port_input_original_pad_clamp(native);
    Pads result{};
    for (std::size_t i = 0; i < result.size(); ++i) {
        const auto& value = native[i];
        result[i] = {value.button, value.stickX, value.stickY, value.substickX, value.substickY,
                     value.triggerLeft, value.triggerRight, value.analogA, value.analogB,
                     value.err, value.pad};
    }
    return result;
}
} // namespace port::input
