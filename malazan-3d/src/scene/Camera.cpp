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
