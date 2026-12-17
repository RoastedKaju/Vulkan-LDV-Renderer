#include "LDVcamera.hpp"
#include "LDVwindow.hpp"

namespace lets {
    void Camera::create(Window *window, const CameraDesc &desc) {
        window_ = window;
        desc_ = desc;
        velocity_ = glm::vec3(0.0f);
        first_mouse_ = true;

        // Default to cursor captured if window exists
        if (window_ && window_->handle()) {
            capture_mouse(true);
        }
    }

    void Camera::update(float delta_time) {
        if (!window_ || !window_->handle()) {
            return;
        }

        GLFWwindow *glfw_win = window_->handle();
        const float dt = std::clamp(delta_time, 0.0f, 0.1f);

        // Mouse look
        if (mouse_captured_) {
            double mx = 0.0;
            double my = 0.0;
            glfwGetCursorPos(glfw_win, &mx, &my);

            if (first_mouse_) {
                last_mouse_x_ = mx;
                last_mouse_y_ = my;
                first_mouse_ = false;
            }

            const double dx = mx - last_mouse_x_;
            const double dy = my - last_mouse_y_;
            last_mouse_x_ = mx;
            last_mouse_y_ = my;

            target_yaw_ += static_cast<float>(dx) * desc_.mouse_sensitivity;
            target_pitch_ -= static_cast<float>(dy) * desc_.mouse_sensitivity;
            target_pitch_ = std::clamp(target_pitch_, -desc_.pitch_limit, desc_.pitch_limit);
        }

        const float rot_alpha = exp_factor(desc_.rotation_smoothing, dt);
        yaw_ += (target_yaw_ - yaw_) * rot_alpha;
        pitch_ += (target_pitch_ - pitch_) * rot_alpha;

        glm::vec3 move_dir(0.0f);
        const glm::vec3 fwd = forward();
        const glm::vec3 rgt = right();
        constexpr glm::vec3 world_up(0.0f, 1.0f, 0.0f);

        if (glfwGetKey(glfw_win, GLFW_KEY_W) == GLFW_PRESS) move_dir += fwd;
        if (glfwGetKey(glfw_win, GLFW_KEY_S) == GLFW_PRESS) move_dir -= fwd;
        if (glfwGetKey(glfw_win, GLFW_KEY_D) == GLFW_PRESS) move_dir += rgt;
        if (glfwGetKey(glfw_win, GLFW_KEY_A) == GLFW_PRESS) move_dir -= rgt;
        if (glfwGetKey(glfw_win, GLFW_KEY_E) == GLFW_PRESS || glfwGetKey(glfw_win, GLFW_KEY_SPACE) == GLFW_PRESS) {
            move_dir += world_up;
        }
        if (glfwGetKey(glfw_win, GLFW_KEY_Q) == GLFW_PRESS || glfwGetKey(glfw_win, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS) {
            move_dir -= world_up;
        }

        if (glm::dot(move_dir, move_dir) > 1e-6f) {
            move_dir = glm::normalize(move_dir);
        }

        float speed = desc_.movement_speed;
        if (glfwGetKey(glfw_win, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) {
            speed *= desc_.sprint_multiplier;
        }

        const glm::vec3 target_velocity = move_dir * speed;
        const float move_alpha = exp_factor(desc_.acceleration, dt);
        velocity_ += (target_velocity - velocity_) * move_alpha;

        position_ += velocity_ * dt;
    }

    void Camera::capture_mouse(const bool enabled) {
        mouse_captured_ = enabled;
        first_mouse_ = true;

        if (!window_ || !window_->handle()) {
            return;
        }

        glfwSetInputMode(window_->handle(), GLFW_CURSOR, enabled ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    }

    void Camera::set_position(const glm::vec3 &position) {
        position_ = position;
        velocity_ = glm::vec3(0.0f);
    }

    void Camera::look_at(const glm::vec3 &target) {
        const glm::vec3 dir = target - position_;
        if (glm::dot(dir, dir) < 1e-10f) {
            return;
        }

        const glm::vec3 n = glm::normalize(dir);
        const float pitch_deg = glm::degrees(std::asin(std::clamp(n.y, -1.0f, 1.0f)));
        const float yaw_deg = glm::degrees(std::atan2(n.z, n.x));
        set_rotation(yaw_deg, pitch_deg);
    }

    void Camera::set_rotation(const float yaw_deg, const float pitch_deg) {
        yaw_ = yaw_deg;
        pitch_ = std::clamp(pitch_deg, -desc_.pitch_limit, desc_.pitch_limit);
        target_yaw_ = yaw_;
        target_pitch_ = pitch_;
    }

    glm::vec3 Camera::forward() const {
        const float r_yaw = glm::radians(yaw_);
        const float r_pitch = glm::radians(pitch_);

        glm::vec3 dir;
        dir.x = std::cos(r_yaw) * std::cos(r_pitch);
        dir.y = std::sin(r_pitch);
        dir.z = std::sin(r_yaw) * std::cos(r_pitch);
        return glm::normalize(dir);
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

    glm::mat4 Camera::proj_matrix(const float aspect_ratio) const {
        const float safe_aspect = aspect_ratio > 0.0f ? aspect_ratio : 1.0f;

        // const glm::mat4 proj = glm::perspective(glm::radians(desc_.fov), safe_aspect, desc_.near_plane, desc_.far_plane);
        // return proj;

        return glm::perspectiveRH_ZO(glm::radians(desc_.fov), safe_aspect, desc_.far_plane, desc_.near_plane);
    }
}