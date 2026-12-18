#pragma once

#include <optional>
#include <atomic>
#include <memory>
#include <stop_token>
#include <string>
#include <unordered_map>
#include <vector>
#include <opencv2/core.hpp>
#include <opencv2/objdetect/face.hpp>
#include <opencv2/videoio.hpp>
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include "assets.hpp"
#include "Model.hpp"
#include "camera.hpp"

struct ImGuiContext;
class ShaderProgram;

class App {
    public:
    App() = default;
    ~App();
    
    bool init();
    int run();
    

    private:
    int width{640};
    int height{480};
    float fov{60.0f};
    glm::mat4 projection_matrix{1.0f};
    //camera related
    Camera camera;

    // remember last cursor position, move relative to that in the next frame
    double cursorLastX{ 0 };
    double cursorLastY{ 0 };

    bool init_camera();
    void run_camera();
    void print_GLEW_info();
    bool init_assets();
    bool init_imgui();
    void toggle_fullscreen();
    void update_projection_matrix(void);


    std::optional<cv::Point2f> find_face(const cv::Mat& frame);
    void tracker_thread(cv::VideoCapture & capture);
    void draw_cross_normalized(
        cv::Mat& image,
        cv::Point2f center_normalized,
        int size);
        
    cv::VideoCapture capture;
    std::stop_source tracker_stop_source_;
    std::atomic<bool> no_more_frames{false};
    std::atomic<bool> face_found{false};
    bool is_vsync_on{true};
    // shared library of meshes for all models, automatic resource management 
    std::unordered_map<std::string, std::shared_ptr<Model>> model_library;
    // shared library of shaders for all models, automatic resource management 
    std::unordered_map<std::string, std::shared_ptr<ShaderProgram>> shader_library;
        
    struct NormalizedCoordinates
    {
        float x;
        float y;
    };
    std::atomic<std::shared_ptr<const cv::Mat>> latest_frame{
        nullptr
    };
        
    std::atomic<NormalizedCoordinates> normalized_coordinates{
        NormalizedCoordinates{0.0f, 0.0f}};
            
    cv::Ptr<cv::FaceDetectorYN> face_detector;

    //new GL stuff
    GLFWwindow* window = nullptr;
    ImGuiContext* imgui_context = nullptr;
    bool show_imgui{true};
    bool fullscreen_toggle_requested{false};

    struct WindowBounds
    {
        int x, y, width, height;
    };
    WindowBounds windowed_bounds{};
    bool windowed_maximized{false};

    //Callbacks
    static void error_callback(int error, const char* description);
    static void glfw_key_callback(GLFWwindow* window, int key, int scancode, int action, int mods);
    static void glfw_framebuffer_size_callback(GLFWwindow* window, int width, int height);
    static void glfw_mouse_button_callback(GLFWwindow* window, int button, int action, int mods);
    static void glfw_scroll_callback(GLFWwindow* window, double xoffset, double yoffset);
    static void glfw_cursor_position_callback(GLFWwindow* window, double xpos, double ypos);
    static void APIENTRY gl_debug_callback(
    GLenum source,
    GLenum type,
    GLuint id,
    GLenum severity,
    GLsizei length,
    const GLchar* message,
    const void* userParam);
};
