#pragma once

#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace lets {
    class Window;

    struct CameraDesc {
        float movement_speed = 5.0f;
        float sprint_multiplier = 2.5f;
        float acceleration = 12.0f;
        float mouse_sensitivity = 0.12f;
        float rotation_smoothing = 18.0f;
        float fov = 80.0f;
        float near_plane = 0.1f;
        float far_plane = 1000.0f;
        float pitch_limit = 89.0f;
    };

    class Camera {
    public:
        void create(Window *window, const CameraDesc &desc = {});

        void update(float delta_time);

        void capture_mouse(bool enabled);

        void set_position(const glm::vec3 &position);

        void look_at(const glm::vec3 &target);

        void set_rotation(float yaw_deg, float pitch_deg);

        [[nodiscard]] glm::vec3 forward() const;

        [[nodiscard]] glm::vec3 right() const;

        [[nodiscard]] glm::vec3 up() const;

        [[nodiscard]] glm::mat4 view_matrix() const;

        [[nodiscard]] glm::mat4 proj_matrix(float aspect_ratio) const;

        [[nodiscard]] bool is_mouse_captured() const { return mouse_captured_; }
        [[nodiscard]] const glm::vec3 &position() const { return position_; }
        [[nodiscard]] float yaw() const { return yaw_; }
        [[nodiscard]] float pitch() const { return pitch_; }
        [[nodiscard]] float fov() const { return desc_.fov; } // vertical, degrees
        [[nodiscard]] float near_plane() const { return desc_.near_plane; }

    private:
        static float exp_factor(const float rate, const float dt) {
            return 1.0f - std::exp(-rate * std::max(dt, 0.0f));
        }

        Window *window_{nullptr};
        CameraDesc desc_{};

        glm::vec3 position_{0.0f, 1.5f, 0.0f};
        glm::vec3 velocity_{0.0f};

        float yaw_{-90.0f}; // -Z forward when yaw = -90, pitch = 0
        float pitch_{0.0f};
        float target_yaw_{-90.0f};
        float target_pitch_{0.0f};

        double last_mouse_x_{0.0};
        double last_mouse_y_{0.0};
        bool first_mouse_{true};
        bool mouse_captured_{false};
    };
}
