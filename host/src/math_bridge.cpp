#include "port/math_bridge.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

// These two layouts reproduce the declarations in upstream matrix.cpp. The
// only cross-unit field used is camera->viewMatrix; no target addresses remain.
struct MatrixCamera {
    u8 unk_0x00[0x20];
    RwMatrixTag viewMatrix;
};
struct MatrixCameraTask {
    u8 unk_0x00[0x28];
    MatrixCamera* camera;
};
static_assert(offsetof(MatrixCamera, viewMatrix) == 0x20);
static_assert(offsetof(MatrixCameraTask, camera) == 0x28);
static_assert(sizeof(RwMatrixTag) == 64 && sizeof(RwV3d) == 12);
static_assert(sizeof(u32) == 4 && sizeof(f32) == 4);

namespace {

constexpr RwMatrixTag Identity() noexcept
{
    return {{1.0f, 0.0f, 0.0f}, 0x20003u,
            {0.0f, 1.0f, 0.0f}, 0,
            {0.0f, 0.0f, 1.0f}, 0,
            {0.0f, 0.0f, 0.0f}, 0};
}

MatrixCamera g_camera = {{}, Identity()};
MatrixCameraTask g_cameraTask = {{}, &g_camera};
bool g_initialized = false;

bool Finite(const RwV3d& value) noexcept
{
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool Finite(const RwMatrixTag& matrix) noexcept
{
    return Finite(matrix.right) && Finite(matrix.up) && Finite(matrix.at) && Finite(matrix.pos);
}

RwV3d Vector(const RwV3d& value, const RwMatrixTag& matrix) noexcept
{
    // RenderWare basis rows: translation is applied to points separately.
    return {value.x * matrix.right.x + value.y * matrix.up.x + value.z * matrix.at.x,
            value.x * matrix.right.y + value.y * matrix.up.y + value.z * matrix.at.y,
            value.x * matrix.right.z + value.y * matrix.up.z + value.z * matrix.at.z};
}

RwV3d Point(const RwV3d& value, const RwMatrixTag& matrix) noexcept
{
    RwV3d result = Vector(value, matrix);
    result.x += matrix.pos.x;
    result.y += matrix.pos.y;
    result.z += matrix.pos.z;
    return result;
}

RwMatrixTag Product(const RwMatrixTag& first, const RwMatrixTag& second) noexcept
{
    // In row-vector notation first*second applies first, then second.
    RwMatrixTag result = {};
    result.right = Vector(first.right, second);
    result.up = Vector(first.up, second);
    result.at = Vector(first.at, second);
    result.pos = Point(first.pos, second);
    // No unproved identity/orthonormal fast-path flags are retained.
    return result;
}

RwV3d* Transform(RwV3d* out, const RwV3d* input, s32 count,
                 const RwMatrixTag* matrix, bool points) noexcept
{
    if (count < 0 || (count > 0 && (!out || !input || !matrix)))
        return nullptr;
    if (count == 0)
        return out;
    if (static_cast<std::size_t>(count) >
        std::numeric_limits<std::size_t>::max() / sizeof(RwV3d))
        return nullptr;

    // Matrix destinations such as matrix.pos may alias the source matrix.
    const RwMatrixTag saved = *matrix;
    const auto destination = reinterpret_cast<std::uintptr_t>(out);
    const auto source = reinterpret_cast<std::uintptr_t>(input);
    const std::size_t bytes = static_cast<std::size_t>(count) * sizeof(RwV3d);
    const bool reverse = destination > source && destination - source < bytes;
    for (s32 step = 0; step < count; ++step) {
        const s32 i = reverse ? count - step - 1 : step;
        const RwV3d value = input[i];
        out[i] = points ? Point(value, saved) : Vector(value, saved);
    }
    return out;
}

const std::array<f32, 65536>& SineTable() noexcept
{
    // Reconstructed miscs.cpp::njInitSinTable specifies this float expression.
    // Host libm results have not been compared against a GameCube reference.
    static const auto table = [] {
        std::array<f32, 65536> values = {};
        for (u32 index = 0; index < 65536; ++index) {
            const f32 radians = 3.141592f * static_cast<f32>(index * 2u) / 65536.0f;
            values[index] = static_cast<f32>(std::sin(static_cast<double>(radians)));
        }
        return values;
    }();
    return table;
}

} // namespace

extern "C" {
MatrixCameraTask* lbl_8042C1F8 = &g_cameraTask;

RwV3d* fn_8019941C(RwV3d* out, const RwV3d* input, s32 count, const RwMatrixTag* matrix)
{
    return Transform(out, input, count, matrix, true);
}

RwV3d* fn_8019947C(RwV3d* out, const RwV3d* input, s32 count, const RwMatrixTag* matrix)
{
    return Transform(out, input, count, matrix, false);
}

RwMatrixTag* fn_80195B5C(RwMatrixTag* out, const RwMatrixTag* input)
{
    return out && input && port::math::InvertAffine(*out, *input) ? out : nullptr;
}

RwMatrixTag* fn_80195790(
    RwMatrixTag* matrix, const RwV3d* unitAxis, f32 oneMinusCosine, f32 sine, s32 combine)
{
    if (!matrix || !unitAxis || !Finite(*unitAxis) || !std::isfinite(oneMinusCosine) ||
        !std::isfinite(sine) || combine < 0 || combine > 2)
        return nullptr;

    // fn_80195A74.cpp normalizes the axis before calling this core. Do not
    // normalize again here; the core's contract takes an already unit axis.
    const f32 a[3] = {unitAxis->x, unitAxis->y, unitAxis->z};
    if (a[0] == 0.0f && a[1] == 0.0f && a[2] == 0.0f)
        return nullptr;
    const f32 cosine = 1.0f - oneMinusCosine;
    f32 rows[3][3] = {};
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column)
            rows[row][column] = a[row] * a[column] * oneMinusCosine +
                                (row == column ? cosine : 0.0f);
    rows[0][1] += a[2] * sine;
    rows[1][0] -= a[2] * sine;
    rows[0][2] -= a[1] * sine;
    rows[2][0] += a[1] * sine;
    rows[1][2] += a[0] * sine;
    rows[2][1] -= a[0] * sine;

    RwMatrixTag rotation = {};
    rotation.right = {rows[0][0], rows[0][1], rows[0][2]};
    rotation.up = {rows[1][0], rows[1][1], rows[1][2]};
    rotation.at = {rows[2][0], rows[2][1], rows[2][2]};
    rotation.flags = 3;
    switch (combine) {
        case 0: *matrix = rotation; break;
        case 1: {
            const RwMatrixTag saved = *matrix;
            *matrix = Product(rotation, saved);
            break;
        }
        case 2: {
            const RwMatrixTag saved = *matrix;
            *matrix = Product(saved, rotation);
            break;
        }
    }
    return matrix;
}

f32 fn_800D7AE4(s32 angle)
{
    return SineTable()[(static_cast<u32>(angle) + 0x4000u) & 0xffffu];
}

f32 fn_800D7B00(s32 angle)
{
    return SineTable()[static_cast<u32>(angle) & 0xffffu];
}
} // extern "C"

namespace port::math {

void Initialize() noexcept
{
    for (auto& matrix : MatrixStack)
        matrix = {};
    InitMatrix();
    UnitMatrixEx();
    g_camera.viewMatrix = Identity();
    g_cameraTask.camera = &g_camera;
    lbl_8042C1F8 = &g_cameraTask;
    g_initialized = true;
}

std::size_t Depth() noexcept
{
    if (!g_initialized)
        Initialize();
    const auto at = reinterpret_cast<std::uintptr_t>(pCurrentMatrix);
    const auto base = reinterpret_cast<std::uintptr_t>(MatrixStack);
    if (at < base || at - base >= sizeof(MatrixStack) ||
        (at - base) % sizeof(RwMatrixTag) != 0)
        return kMatrixStackCapacity;
    return (at - base) / sizeof(RwMatrixTag);
}

RwMatrixTag* Current() noexcept
{
    return Depth() < kMatrixStackCapacity ? pCurrentMatrix : nullptr;
}

bool PushIdentity() noexcept
{
    const std::size_t depth = Depth();
    if (depth >= kMatrixStackCapacity - 1)
        return false;
    MatrixStack[depth + 1] = {};
    PushUnitMatrix();
    return true;
}

bool PushCopy() noexcept
{
    if (Depth() >= kMatrixStackCapacity - 1)
        return false;
    PushMatrixEx();
    return true;
}

bool Pop() noexcept
{
    const std::size_t depth = Depth();
    if (depth == 0 || depth >= kMatrixStackCapacity)
        return false;
    PopMatrixEx();
    return true;
}

bool SetCameraView(const RwMatrixTag& view) noexcept
{
    if (!Finite(view))
        return false;
    g_camera.viewMatrix = view;
    return true;
}

bool InvertAffine(RwMatrixTag& out, const RwMatrixTag& source) noexcept
{
    if (!Finite(source))
        return false;
    // Snapshot source before writing out so inversion is valid in place.
    const RwMatrixTag saved = source;
    double augmented[3][6] = {
        {saved.right.x, saved.right.y, saved.right.z, 1.0, 0.0, 0.0},
        {saved.up.x, saved.up.y, saved.up.z, 0.0, 1.0, 0.0},
        {saved.at.x, saved.at.y, saved.at.z, 0.0, 0.0, 1.0}
    };
    // Independent affine algebra rather than a retail identity-only stub.
    for (int column = 0; column < 3; ++column) {
        int pivot = column;
        for (int row = column + 1; row < 3; ++row)
            if (std::fabs(augmented[row][column]) > std::fabs(augmented[pivot][column]))
                pivot = row;
        if (augmented[pivot][column] == 0.0)
            return false;
        for (int item = 0; item < 6; ++item) {
            const double temp = augmented[column][item];
            augmented[column][item] = augmented[pivot][item];
            augmented[pivot][item] = temp;
        }
        const double divisor = augmented[column][column];
        for (int item = 0; item < 6; ++item)
            augmented[column][item] /= divisor;
        for (int row = 0; row < 3; ++row) {
            if (row == column)
                continue;
            const double multiplier = augmented[row][column];
            for (int item = 0; item < 6; ++item)
                augmented[row][item] -= multiplier * augmented[column][item];
        }
    }
    RwMatrixTag result = {};
    result.right = {static_cast<f32>(augmented[0][3]), static_cast<f32>(augmented[0][4]), static_cast<f32>(augmented[0][5])};
    result.up = {static_cast<f32>(augmented[1][3]), static_cast<f32>(augmented[1][4]), static_cast<f32>(augmented[1][5])};
    result.at = {static_cast<f32>(augmented[2][3]), static_cast<f32>(augmented[2][4]), static_cast<f32>(augmented[2][5])};
    const RwV3d translation = Vector(saved.pos, result);
    result.pos = {-translation.x, -translation.y, -translation.z};
    if (!Finite(result))
        return false;
    out = result;
    return true;
}

} // namespace port::math
