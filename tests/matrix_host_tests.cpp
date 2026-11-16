#include "port/math_bridge.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

namespace {
int checks = 0;
int failures = 0;

void Check(bool valid, const char* name)
{
    ++checks;
    if (!valid) {
        ++failures;
        std::printf("FAIL: %s\n", name);
    }
}

bool Near(float value, float expected, float tolerance = 0.00004f)
{
    return std::isfinite(value) && std::fabs(value - expected) <= tolerance;
}

bool Near(const RwV3d& value, float x, float y, float z)
{
    return Near(value.x, x) && Near(value.y, y) && Near(value.z, z);
}

RwMatrixTag Identity()
{
    RwMatrixTag value = {};
    UnitMatrix(&value);
    return value;
}

void TestInitializationAndStack()
{
    using namespace port::math;
    Initialize();
    Check(Depth() == 0 && Current() == MatrixStack, "unchanged upstream InitMatrix owns the stack base");
    Check(Near(Current()->right, 1, 0, 0) && Near(Current()->up, 0, 1, 0) &&
          Near(Current()->at, 0, 0, 1) && Near(Current()->pos, 0, 0, 0),
          "unchanged upstream UnitMatrixEx initializes all affine fields");
    Check(Current()->flags == 0x20003u, "original identity flags retained");
    Check(!Pop() && Current() == MatrixStack, "checked stack rejects underflow without calling raw PopMatrixEx");
    Current()->pos = {7, 8, 9};
    const RwMatrixTag before = *Current();
    Check(PushCopy() && Depth() == 1 && std::memcmp(Current(), &before, sizeof(before)) == 0,
          "checked copy invokes upstream PushMatrixEx and preserves the complete matrix");
    Current()->pos.x = 99;
    Check(Pop() && Near(Current()->pos, 7, 8, 9), "pop returns to unchanged parent matrix");
    Check(PushIdentity() && Depth() == 1 && Near(Current()->pos, 0, 0, 0),
          "identity push clears reused slot before upstream identity initialization");
    Check(Pop(), "identity push balances");
    bool pushed = true;
    for (std::size_t i = 1; i < kMatrixStackCapacity; ++i)
        pushed = pushed && PushIdentity();
    Check(pushed && Depth() == 63 && Current() == &MatrixStack[63], "all 64 valid stack entries usable");
    const auto* top = Current();
    Check(!PushCopy() && !PushIdentity() && Current() == top, "both push forms reject overflow before unsafe raw increments");
    bool popped = true;
    for (std::size_t i = 1; i < kMatrixStackCapacity; ++i)
        popped = popped && Pop();
    Check(popped && Depth() == 0 && !Pop(), "full stack unwinds to its base");
    pCurrentMatrix = nullptr;
    Check(Current() == nullptr && !PushCopy() && !PushIdentity() && !Pop(),
          "invalid external stack pointer contained without dereference");
    Initialize();
    Check(Current() == MatrixStack && Depth() == 0, "host initialization restores valid upstream stack state");
}

void TestPointAndVectorTransforms()
{
    RwMatrixTag affine = Identity();
    affine.flags = 0;
    affine.right.x = 2;
    affine.up.y = 3;
    affine.at.z = 4;
    affine.pos = {10, -5, 2};
    const RwV3d input[] = {{1, 2, 3}, {-2, 0, 1}, {0, -1, -2}};
    RwV3d points[3] = {};
    CalcPoints(&affine, input, points, 3);
    Check(Near(points[0], 12, 1, 14) && Near(points[1], 6, -5, 6) && Near(points[2], 10, -8, -6),
          "original CalcPoints transforms every point with affine translation");
    RwV3d vector = {};
    CalcVector(&affine, input, &vector);
    Check(Near(vector, 2, 6, 12), "original CalcVector excludes translation");
    RwV3d single = {};
    CalcPoint(&affine, input, &single);
    Check(Near(single, 12, 1, 14), "original single-point path agrees with batch path");
    Check(fn_8019941C(points, input, 3, &affine) == points &&
          fn_8019947C(points, input, 3, &affine) == points,
          "both C ABI adapters return destination pointer");
    Check(Near(points[2], 0, -3, -8), "batch vectors omit translation for every element");
    RwV3d aliased[] = {input[0], input[1], input[2]};
    CalcPoints(&affine, aliased, aliased, 3);
    Check(Near(aliased[0], 12, 1, 14) && Near(aliased[2], 10, -8, -6),
          "in-place point aliasing used by reconstructed callers is supported");
    CalcVector(&affine, &aliased[0], &aliased[0]);
    Check(Near(aliased[0], 24, 3, 56), "in-place vector transform captures all input coordinates first");
    RwV3d overlap[] = {input[0], input[1], input[2], {0, 0, 0}};
    fn_8019941C(overlap + 1, overlap, 3, &affine);
    Check(Near(overlap[1], 12, 1, 14) && Near(overlap[2], 6, -5, 6) && Near(overlap[3], 10, -8, -6),
          "forward overlapping buffers do not destroy unread input");
    fn_8019947C(overlap, overlap + 1, 3, &affine);
    Check(Near(overlap[0], 24, 3, 56) && Near(overlap[2], 20, -24, -24),
          "backward overlapping buffers remain safe");
    RwMatrixTag matrixAlias = affine;
    CalcPoint(&matrixAlias, input, &matrixAlias.pos);
    Check(Near(matrixAlias.pos, 12, 1, 14), "output may alias matrix.pos while using a matrix snapshot");
    const RwV3d canary = {8, 7, 6};
    single = canary;
    Check(fn_8019941C(&single, nullptr, 0, nullptr) == &single && Near(single, 8, 7, 6),
          "zero point count does not access input or matrix");
    Check(!fn_8019941C(&single, input, -1, &affine) && Near(single, 8, 7, 6), "negative count rejected without writes");
    Check(!fn_8019947C(&single, nullptr, 1, &affine) && Near(single, 8, 7, 6), "missing nonempty input rejected");
    Check(!fn_8019941C(&single, input, 1, nullptr) && Near(single, 8, 7, 6), "missing transform rejected");
    if constexpr (sizeof(std::size_t) == 4)
        Check(!fn_8019941C(&single, input, std::numeric_limits<s32>::max(), &affine) &&
              Near(single, 8, 7, 6), "32-bit point-count byte overflow rejected before any access");
    port::math::Initialize();
    *port::math::Current() = affine;
    CalcPoint(nullptr, input, &single);
    Check(Near(single, 12, 1, 14), "null matrix selects original current-matrix global");
}

void TestAnglesAndComposition()
{
    Check(Near(fn_800D7B00(0), 0) && Near(fn_800D7AE4(0), 1), "BAMS zero sine/cosine convention");
    Check(Near(fn_800D7B00(0x4000), 1) && Near(fn_800D7AE4(0x8000), -1), "BAMS quarter/half turns");
    Check(Near(fn_800D7B00(-0x4000), -1) && fn_800D7B00(1234) == fn_800D7B00(1234 + 0x10000),
          "negative and wrapped integer angles index a full 65536-step turn");
    RwMatrixTag x = Identity(), y = Identity(), z = Identity();
    RotateX(&x, 0x4000);
    RotateY(&y, 0x4000);
    RotateZ(&z, 0x4000);
    RwV3d result = {};
    const RwV3d axisX = {1, 0, 0}, axisY = {0, 1, 0}, axisZ = {0, 0, 1};
    CalcVector(&x, &axisY, &result);
    Check(Near(result, 0, 0, 1), "positive X quarter-turn maps Y to Z");
    CalcVector(&y, &axisZ, &result);
    Check(Near(result, 1, 0, 0), "positive Y quarter-turn maps Z to X");
    CalcVector(&z, &axisX, &result);
    Check(Near(result, 0, 1, 0), "positive Z quarter-turn maps X to Y");
    RwMatrixTag xy = Identity(), yx = Identity();
    RotateX(&xy, 0x4000); RotateY(&xy, 0x4000);
    RotateY(&yx, 0x4000); RotateX(&yx, 0x4000);
    CalcVector(&xy, &axisZ, &result);
    Check(Near(result, 1, 0, 0), "PRECONCAT applies the new local Y rotation before the prior X transform");
    CalcVector(&yx, &axisZ, &result);
    Check(Near(result, 0, -1, 0), "reversing original Rotate calls changes composition as expected");
    RwMatrixTag pre = Identity(), post = Identity(), replace = Identity();
    pre.pos = post.pos = replace.pos = {10, 0, 0};
    fn_80195790(&pre, &axisZ, 1, 1, 1);
    fn_80195790(&post, &axisZ, 1, 1, 2);
    fn_80195790(&replace, &axisZ, 1, 1, 0);
    Check(Near(pre.pos, 10, 0, 0) && Near(post.pos, 0, 10, 0) && Near(replace.pos, 0, 0, 0),
          "replace/pre/post preserve distinct RenderWare affine composition order");
    RwMatrixTag uninitialized;
    Check(fn_80195790(&uninitialized, &axisZ, 1, 1, 0) == &uninitialized &&
          Near(uninitialized.right, 0, 1, 0) && Near(uninitialized.pos, 0, 0, 0),
          "replace initializes an unwritten matrix without reading its prior contents");
    RwMatrixTag aliasAxis = Identity();
    fn_80195790(&aliasAxis, &aliasAxis.right, 1, 1, 0);
    CalcVector(&aliasAxis, &axisY, &result);
    Check(Near(result, 0, 0, 1), "axis pointer may alias destination matrix");
    const RwMatrixTag before = pre;
    Check(!fn_80195790(&pre, &axisZ, 1, 1, 3) && !std::memcmp(&pre, &before, sizeof(pre)),
          "unknown combine mode rejected without modifying matrix");
}

void TestAffineInversionAndCamera()
{
    RwMatrixTag transform = {};
    transform.right = {0, 2, 0};
    transform.up = {-3, 0, 0};
    transform.at = {0, 0, 4};
    transform.pos = {10, -5, 2};
    RwMatrixTag inverse = {};
    Check(port::math::InvertAffine(inverse, transform), "full affine inverse supports rotation, translation and nonuniform scale");
    const RwV3d input[] = {{1, 2, 3}, {-4, 1, -2}, {0, 0, 0}};
    RwV3d transformed[3] = {}, restored[3] = {};
    CalcPoints(&transform, input, transformed, 3);
    CalcPoints(&inverse, transformed, restored, 3);
    Check(Near(restored[0], 1, 2, 3) && Near(restored[1], -4, 1, -2) && Near(restored[2], 0, 0, 0),
          "scaled rotated points round-trip through affine inverse");
    RwMatrixTag inPlace = transform;
    Check(fn_80195B5C(&inPlace, &inPlace) == &inPlace, "C ABI inverse supports destination/source aliasing");
    CalcPoint(&inPlace, &transformed[0], &restored[0]);
    Check(Near(restored[0], 1, 2, 3), "in-place inverse preserves affine result");
    RwMatrixTag viaGame = transform;
    njInvertMatrix(&viaGame);
    CalcPoint(&viaGame, &transformed[1], &restored[1]);
    Check(Near(restored[1], -4, 1, -2), "unchanged upstream njInvertMatrix uses the real host affine implementation");
    RwMatrixTag singular = transform;
    singular.up = singular.right;
    const RwMatrixTag before = inverse;
    Check(!port::math::InvertAffine(inverse, singular) && !std::memcmp(&inverse, &before, sizeof(inverse)),
          "checked singular inverse leaves destination intact");
    singular = transform;
    singular.at.x = std::numeric_limits<float>::quiet_NaN();
    Check(!port::math::InvertAffine(inverse, singular) && !std::memcmp(&inverse, &before, sizeof(inverse)),
          "non-finite inverse rejected without writes");
    port::math::Initialize();
    const RwV3d point = {1, 2, 4};
    RwV2d screen = {};
    ProjectScreen(nullptr, const_cast<RwV3d*>(&point), &screen);
    Check(Near(screen.x, 160) && Near(screen.y, 240), "default host camera makes upstream null-camera projection valid");
    RwMatrixTag camera = Identity();
    camera.pos = {2, -1, 2};
    Check(port::math::SetCameraView(camera), "finite host camera accepted");
    ProjectScreen(nullptr, const_cast<RwV3d*>(&point), &screen);
    Check(Near(screen.x, 320) && Near(screen.y, 80), "reconstructed camera accessor reads host-owned view at original offsets");
    RwV3d inputPoint = point;
    RwMatrixTag explicitCamera = Identity();
    ProjectScreen(&explicitCamera, &inputPoint, &screen);
    Check(Near(screen.x, 160) && Near(screen.y, 240), "explicit projection matrix takes priority over camera global");
    camera.pos.x = std::numeric_limits<float>::infinity();
    Check(!port::math::SetCameraView(camera), "non-finite camera rejected");
    ProjectScreen(nullptr, &inputPoint, &screen);
    Check(Near(screen.x, 320) && Near(screen.y, 80), "failed camera update preserves last valid view");
}
} // namespace

int main()
{
    TestInitializationAndStack();
    TestPointAndVectorTransforms();
    TestAnglesAndComposition();
    TestAffineInversionAndCamera();
    std::printf("Original matrix module + Windows host bridge: %d checks, %d failures\n", checks, failures);
    std::puts("Host semantics only; GameCube floating-point/runtime parity is not verified.");
    return failures ? 1 : 0;
}
