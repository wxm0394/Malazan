#include "scene/Camera.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace malazan3d {

Camera::Camera() = default;

void Camera::set_perspective(float fov_y_degrees, float aspect, float near_plane, float far_plane) {
    fov_y_deg_ = std::clamp(fov_y_degrees, 25.0f, 110.0f);
    aspect_ = std::max(aspect, 0.1f);
    near_plane_ = std::max(near_plane, 0.01f);
    far_plane_ = std::max(far_plane, near_plane_ + 1.0f);
}

void Camera::look_at(const glm::vec3& pos, const glm::vec3& target) {
    position_ = pos;
    const glm::vec3 dir = glm::normalize(target - pos);
    pitch_ = std::clamp(std::asin(dir.y), -1.48f, 1.48f);
    yaw_ = std::atan2(dir.z, dir.x);
}

void Camera::set_mode(CameraMode mode) {
    mode_ = mode;
    if (mode_ == CameraMode::TacticalIsometric) {
        sync_tactical_pose();
    }
}

void Camera::toggle_mode() {
    if (mode_ == CameraMode::TacticalIsometric) {
        mode_ = CameraMode::FreeFly;
    } else {
        mode_ = CameraMode::TacticalIsometric;
        sync_tactical_pose();
    }
}

void Camera::move_local(float forward_in, float right_in, float up_in, float dt, bool sprint) {
    const float speed = move_speed_ * (sprint ? 2.4f : 1.0f);
    const glm::vec3 f = forward();
    const glm::vec3 r = right();
    glm::vec3 delta = f * forward_in + r * right_in + glm::vec3(0.0f, 1.0f, 0.0f) * up_in;
    const float len = glm::length(delta);
    if (len > 1e-4f) {
        delta /= len;
        position_ += delta * (speed * dt);
        if (position_.y < 0.6f) {
            position_.y = 0.6f;
        }
    }
}

void Camera::rotate(float delta_yaw_rad, float delta_pitch_rad) {
    yaw_ += delta_yaw_rad;
    pitch_ = std::clamp(pitch_ + delta_pitch_rad, -1.48f, 1.48f);
}

void Camera::adjust_speed(float scroll_delta) {
    move_speed_ = std::clamp(move_speed_ * std::pow(1.15f, scroll_delta), 1.5f, 35.0f);
}

void Camera::focus_tactical(const glm::vec3& world_target, bool snap) {
    desired_pivot_ = world_target;
    if (snap) {
        pivot_ = world_target;
        if (mode_ == CameraMode::TacticalIsometric) {
            sync_tactical_pose();
        }
    }
}

void Camera::pan_tactical(float forward_in, float right_in, float dt, bool sprint) {
    const float pan_speed = (8.0f + orbit_distance_ * 0.45f) * (sprint ? 2.0f : 1.0f);
    glm::vec3 f = forward();
    f.y = 0.0f;
    if (glm::length(f) > 1e-4f) {
        f = glm::normalize(f);
    } else {
        f = glm::vec3(0.0f, 0.0f, -1.0f);
    }
    const glm::vec3 r = glm::normalize(glm::cross(f, glm::vec3(0.0f, 1.0f, 0.0f)));
    glm::vec3 delta = f * forward_in + r * right_in;
    const float len = glm::length(delta);
    if (len > 1e-4f) {
        delta /= len;
        desired_pivot_ += delta * (pan_speed * dt);
        desired_pivot_.x = std::clamp(desired_pivot_.x, -22.0f, 22.0f);
        desired_pivot_.z = std::clamp(desired_pivot_.z, -22.0f, 22.0f);
    }
}

void Camera::orbit_tactical(float delta_yaw_rad, float delta_pitch_rad) {
    orbit_yaw_ += delta_yaw_rad;
    orbit_pitch_ = std::clamp(orbit_pitch_ + delta_pitch_rad, 0.35f, 1.38f);
    if (mode_ == CameraMode::TacticalIsometric) {
        sync_tactical_pose();
    }
}

void Camera::zoom_tactical(float scroll_delta) {
    orbit_distance_ = std::clamp(orbit_distance_ * std::pow(0.88f, scroll_delta), 8.5f, 44.0f);
    if (mode_ == CameraMode::TacticalIsometric) {
        sync_tactical_pose();
    }
}

void Camera::update(float dt) {
    if (mode_ != CameraMode::TacticalIsometric) {
        return;
    }
    const float alpha = 1.0f - std::exp(-10.0f * std::clamp(dt, 0.0f, 0.1f));
    pivot_ = glm::mix(pivot_, desired_pivot_, alpha);
    sync_tactical_pose();
}

void Camera::sync_tactical_pose() {
    const float cp = std::cos(orbit_pitch_);
    const glm::vec3 offset(
        std::cos(orbit_yaw_) * cp * orbit_distance_,
        std::sin(orbit_pitch_) * orbit_distance_,
        std::sin(orbit_yaw_) * cp * orbit_distance_
    );
    look_at(pivot_ + offset, pivot_);
}

std::optional<glm::vec3> Camera::screen_to_plane(
    float screen_x,
    float screen_y,
    float viewport_w,
    float viewport_h,
    float plane_y
) const {
    if (viewport_w <= 1.0f || viewport_h <= 1.0f) {
        return std::nullopt;
    }

    // Vulkan NDC: X in [-1, 1] left->right, Y in [-1, 1] top->bottom (matching proj_matrix Y-flip), Z in [0, 1].
    const float ndc_x = (2.0f * screen_x / viewport_w) - 1.0f;
    const float ndc_y = (2.0f * screen_y / viewport_h) - 1.0f;

    const glm::mat4 inv_vp = glm::inverse(view_proj_matrix());
    glm::vec4 near_h = inv_vp * glm::vec4(ndc_x, ndc_y, 0.0f, 1.0f);
    glm::vec4 far_h  = inv_vp * glm::vec4(ndc_x, ndc_y, 1.0f, 1.0f);
    if (std::abs(near_h.w) < 1e-6f || std::abs(far_h.w) < 1e-6f) {
        return std::nullopt;
    }

    const glm::vec3 ray_origin = glm::vec3(near_h) / near_h.w;
    const glm::vec3 ray_end    = glm::vec3(far_h) / far_h.w;
    const glm::vec3 ray_dir    = glm::normalize(ray_end - ray_origin);

    if (std::abs(ray_dir.y) < 1e-5f) {
        return std::nullopt;
    }
    const float t = (plane_y - ray_origin.y) / ray_dir.y;
    if (t <= 0.0f) {
        return std::nullopt;
    }
    return ray_origin + ray_dir * t;
}

glm::vec3 Camera::forward() const {
    const float cp = std::cos(pitch_);
    return glm::normalize(glm::vec3(
        std::cos(yaw_) * cp,
        std::sin(pitch_),
        std::sin(yaw_) * cp
    ));
}

glm::vec3 Camera::right() const {
    return glm::normalize(glm::cross(forward(), glm::vec3(0.0f, 1.0f, 0.0f)));
}

glm::vec3 Camera::up() const {
    return glm::normalize(glm::cross(right(), forward()));
}

glm::mat4 Camera::view_matrix() const {
    return glm::lookAt(position_, position_ + forward(), glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::mat4 Camera::proj_matrix() const {
    // GLM_FORCE_DEPTH_ZERO_TO_ONE is enabled in CMake for Vulkan [0, 1] NDC depth.
    glm::mat4 p = glm::perspectiveRH_ZO(glm::radians(fov_y_deg_), aspect_, near_plane_, far_plane_);
    p[1][1] *= -1.0f; // Vulkan NDC Y points downward
    return p;
}

glm::mat4 Camera::view_proj_matrix() const {
    return proj_matrix() * view_matrix();
}

} // namespace malazan3d
