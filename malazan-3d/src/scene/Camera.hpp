#pragma once

#include <glm/glm.hpp>
#include <optional>

namespace malazan3d {

enum class CameraMode : uint8_t {
    TacticalIsometric = 0, // 3D 等距/斜俯战术视角（默认，支持平移/环绕/缩放/射线拾取）
    FreeFly           = 1  // 自由飞行漫游视角（WASD + 右键旋转）
};

class Camera {
public:
    Camera();

    void set_perspective(float fov_y_degrees, float aspect, float near_plane, float far_plane);
    void look_at(const glm::vec3& pos, const glm::vec3& target);

    // Dual-mode camera switching
    void set_mode(CameraMode mode);
    void toggle_mode();
    [[nodiscard]] CameraMode mode() const { return mode_; }

    // First-person / free-fly navigation
    void move_local(float forward, float right, float up, float dt, bool sprint);
    void rotate(float delta_yaw_rad, float delta_pitch_rad);
    void adjust_speed(float scroll_delta);

    // Tactical isometric orbital navigation
    void focus_tactical(const glm::vec3& world_target, bool snap = false);
    void pan_tactical(float forward, float right, float dt, bool sprint);
    void orbit_tactical(float delta_yaw_rad, float delta_pitch_rad);
    void zoom_tactical(float scroll_delta);
    void update(float dt);

    // 3D mouse raycast against horizontal plane y == plane_y (Vulkan NDC Y-down)
    [[nodiscard]] std::optional<glm::vec3> screen_to_plane(
        float screen_x,
        float screen_y,
        float viewport_w,
        float viewport_h,
        float plane_y = 0.0f
    ) const;

    [[nodiscard]] glm::vec3 position() const { return position_; }
    [[nodiscard]] glm::vec3 tactical_pivot() const { return pivot_; }
    [[nodiscard]] float orbit_distance() const { return orbit_distance_; }
    [[nodiscard]] glm::vec3 forward() const;
    [[nodiscard]] glm::vec3 right() const;
    [[nodiscard]] glm::vec3 up() const;

    [[nodiscard]] glm::mat4 view_matrix() const;
    // Vulkan clip-space projection (Y-flipped, depth [0, 1])
    [[nodiscard]] glm::mat4 proj_matrix() const;
    [[nodiscard]] glm::mat4 view_proj_matrix() const;

private:
    void sync_tactical_pose();

    CameraMode mode_ = CameraMode::FreeFly;

    glm::vec3 position_{0.0f, 4.8f, 15.5f};
    float yaw_ = -1.5707963f; // Looking toward -Z
    float pitch_ = -0.22f;

    // Tactical isometric orbit state
    glm::vec3 pivot_{0.0f, 0.8f, 0.0f};
    glm::vec3 desired_pivot_{0.0f, 0.8f, 0.0f};
    float orbit_yaw_ = 0.7853982f;    // 45 degrees isometric diagonal
    float orbit_pitch_ = 0.84f;       // ~48 degrees top-down elevation
    float orbit_distance_ = 22.0f;

    float fov_y_deg_ = 55.0f;
    float aspect_ = 16.0f / 9.0f;
    float near_plane_ = 0.1f;
    float far_plane_ = 180.0f;
    float move_speed_ = 7.5f;
};

} // namespace malazan3d
