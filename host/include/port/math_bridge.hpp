#pragma once

#include <cstddef>

// The reconstructed shared types define NULL for their original compiler.
// Do not change that upstream header or leak its macro into Windows headers.
#pragma push_macro("NULL")
#undef NULL
#include "game/matrix.h"
#pragma pop_macro("NULL")

namespace port::math {

inline constexpr std::size_t kMatrixStackCapacity = 64;

// Host-owned initialization around the unchanged reconstructed game module.
// The original stack is global; access these APIs on one thread only.
void Initialize() noexcept;
RwMatrixTag* Current() noexcept;
std::size_t Depth() noexcept;
bool PushIdentity() noexcept;
bool PushCopy() noexcept;
bool Pop() noexcept;
bool SetCameraView(const RwMatrixTag& view) noexcept;

// Full affine inverse. Rejects singular/non-finite input without changing out.
// Use this checked interface instead of njInvertMatrix for untrusted matrices.
bool InvertAffine(RwMatrixTag& out, const RwMatrixTag& source) noexcept;

} // namespace port::math

// Typed host implementations for the six unresolved helpers used by the
// reconstructed matrix.cpp. These are host contracts, not verified GC matches.
extern "C" {
RwV3d* fn_8019941C(RwV3d* out, const RwV3d* input, s32 count, const RwMatrixTag* matrix);
RwV3d* fn_8019947C(RwV3d* out, const RwV3d* input, s32 count, const RwMatrixTag* matrix);
RwMatrixTag* fn_80195B5C(RwMatrixTag* out, const RwMatrixTag* input);
RwMatrixTag* fn_80195790(
    RwMatrixTag* matrix, const RwV3d* unitAxis, f32 oneMinusCosine, f32 sine, s32 combine);
f32 fn_800D7AE4(s32 angle);
f32 fn_800D7B00(s32 angle);
}
