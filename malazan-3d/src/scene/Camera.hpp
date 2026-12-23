#pragma once

#include <glm/glm.hpp>

namespace malazan3d {

class Camera {
public:
    Camera();

    void set_perspective(float fov_y_degrees, float aspect, float near_plane, float far_plane);
    void look_at(const glm::vec3& pos, const glm::vec3& target);

    // First-person / free-fly navigation
    void move_local(float forward, float right, float up, float dt, bool sprint);
    void rotate(float delta_yaw_rad, float delta_pitch_rad);
    void adjust_speed(float scroll_delta);

    [[nodiscard]] glm::vec3 position() const { return position_; }
    [[nodiscard]] glm::vec3 forward() const;
    [[nodiscard]] glm::vec3 right() const;
    [[nodiscard]] glm::vec3 up() const;

    [[nodiscard]] glm::mat4 view_matrix() const;
    // Vulkan clip-space projection (Y-flipped, depth [0, 1])
    [[nodiscard]] glm::mat4 proj_matrix() const;
    [[nodiscard]] glm::mat4 view_proj_matrix() const;

private:
    glm::vec3 position_{0.0f, 4.8f, 15.5f};
    float yaw_ = -1.5707963f; // Looking toward -Z
    float pitch_ = -0.22f;

    float fov_y_deg_ = 55.0f;
    float aspect_ = 16.0f / 9.0f;
    float near_plane_ = 0.1f;
    float far_plane_ = 180.0f;
    float move_speed_ = 7.5f;
};

} // namespace malazan3d
