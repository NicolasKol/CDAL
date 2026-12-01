// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace bsx::lua {

// The same inline packed record is used for the local and relative transforms.
// Scale XYZ, quaternion XYZW, local XYZ, signed X/Z sectors (1000 world units).
struct PositionPackedTransform {
    float scale[3], rotation[4], position[3];
    int16_t cell_x, cell_z;
};
static_assert(sizeof(PositionPackedTransform) == 0x2c);
static_assert(offsetof(PositionPackedTransform, position) == 0x1c);
static_assert(offsetof(PositionPackedTransform, cell_x) == 0x28);

inline bool compute_world_transform(const unsigned char (&bytes)[0x78], std::size_t relative_offset,
                                    double (&out)[3], bool& has_yaw, double& yaw_deg,
                                    const char*& reason) noexcept {
    has_yaw = false;
    yaw_deg = 0.0;
    if (relative_offset < sizeof(PositionPackedTransform) ||
        relative_offset > 0x78 - sizeof(PositionPackedTransform) ||
        relative_offset % alignof(float) != 0) {
        reason = "invalid relative transform offset";
        return false;
    }
    PositionPackedTransform local{}, relative{};
    std::memcpy(&local, bytes, sizeof local);
    std::memcpy(&relative, bytes + relative_offset, sizeof relative);
    for (float v : local.position)
        if (!std::isfinite(v)) { reason = "non-finite player position"; return false; }
    for (float v : relative.position)
        if (!std::isfinite(v)) { reason = "non-finite relative position"; return false; }
    for (float v : relative.scale)
        if (!std::isfinite(v) || v <= 0.0f) { reason = "invalid relative transform scale"; return false; }
    double norm = 0.0;
    for (float v : relative.rotation) {
        if (!std::isfinite(v)) { reason = "non-finite relative rotation"; return false; }
        norm += static_cast<double>(v) * v;
    }
    if (std::abs(norm - 1.0) > 0.001) { reason = "relative rotation is not normalized"; return false; }
    const double v[3] = {
        (local.position[0] + 1000.0 * local.cell_x) * relative.scale[0],
        static_cast<double>(local.position[1]) * relative.scale[1],
        (local.position[2] + 1000.0 * local.cell_z) * relative.scale[2]};
    const double q[4] = {relative.rotation[0], relative.rotation[1], relative.rotation[2], relative.rotation[3]};
    const double t[3] = {2.0 * (q[1] * v[2] - q[2] * v[1]),
                         2.0 * (q[2] * v[0] - q[0] * v[2]),
                         2.0 * (q[0] * v[1] - q[1] * v[0])};
    // The native packed-position branch rotates scaled local coordinates, then adds
    // the inline relative origin. It follows no pointer and takes no lock.
    out[0] = v[0] + q[3] * t[0] + q[1] * t[2] - q[2] * t[1] + relative.position[0] + 1000.0 * relative.cell_x;
    out[1] = v[1] + q[3] * t[1] + q[2] * t[0] - q[0] * t[2] + relative.position[1];
    out[2] = v[2] + q[3] * t[2] + q[0] * t[1] - q[1] * t[0] + relative.position[2] + 1000.0 * relative.cell_z;
    for (double value : out)
        if (!std::isfinite(value)) { reason = "non-finite world position"; return false; }
    for (unsigned axis : {0u, 2u}) {
        const double cell = std::trunc(out[axis] / 1000.0);
        if (cell < INT16_MIN || cell > INT16_MAX) { reason = "world position exceeds sector range"; return false; }
    }
    // Transform::Compose (0x14D1540 -> 0x464640) multiplies q_rel * q_loc in (x, y, z, w) layout.
    double norm_loc = 0.0;
    bool loc_ok = true;
    for (float rv : local.rotation) {
        if (!std::isfinite(rv)) { loc_ok = false; break; }
        norm_loc += static_cast<double>(rv) * rv;
    }
    if (loc_ok && std::abs(norm_loc - 1.0) <= 0.001) {
        const double l[4] = {local.rotation[0], local.rotation[1], local.rotation[2], local.rotation[3]};
        double qw = q[3] * l[3] - q[0] * l[0] - q[1] * l[1] - q[2] * l[2];
        double qx = q[3] * l[0] + q[0] * l[3] + (q[1] * l[2] - q[2] * l[1]);
        double qy = q[3] * l[1] + q[1] * l[3] + (q[2] * l[0] - q[0] * l[2]);
        double qz = q[3] * l[2] + q[2] * l[3] + (q[0] * l[1] - q[1] * l[0]);
        const double n = std::sqrt(qx * qx + qy * qy + qz * qz + qw * qw);
        if (std::isfinite(n) && n > 0.5) {
            qx /= n; qy /= n; qz /= n; qw /= n;
            const double rad = std::atan2(2.0 * (qw * qy + qx * qz), 1.0 - 2.0 * (qy * qy + qz * qz));
            if (std::isfinite(rad)) {
                constexpr double rad_to_deg = 57.2957795130823208768;
                yaw_deg = rad * rad_to_deg;
                has_yaw = true;
            }
        }
    }
    return true;
}

inline bool compute_world_position(const unsigned char (&bytes)[0x78], std::size_t relative_offset,
                                   double (&out)[3], const char*& reason) noexcept {
    bool has_yaw = false;
    double yaw_deg = 0.0;
    return compute_world_transform(bytes, relative_offset, out, has_yaw, yaw_deg, reason);
}

} // namespace bsx::lua
