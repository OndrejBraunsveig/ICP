#include "app.hpp"

#include <thread>
#include <optional>
#include <atomic>
#include <iostream>
#include <algorithm>
#include <cstdlib>
#include <chrono>
#include <stack>
#include <random>
#include <opencv2/opencv.hpp>
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <string>
#include <filesystem>
#include <stdexcept>
#include <opencv2/highgui.hpp>
#include <opencv2/imgproc.hpp>

#include "fps_meter.hpp"
#include "assets.hpp"
#include "Mesh.hpp"
#include "OBJloader.hpp"
#include "ShaderProgram.hpp"
#include "meshgen.hpp"

bool App::init_camera()
{
    constexpr const char *model_path =
        "resources/face_detection_yunet_2023mar.onnx";

    try
    {
        face_detector = cv::FaceDetectorYN::create(
            model_path,
            "",
            cv::Size(320, 320),
            0.7f,
            0.3f,
            5000);
    }
    catch (const cv::Exception &error)
    {
        std::cerr << "Could not load face detector: " << error.what() << '\n';
        return false;
    }

    if (!face_detector)
    {
        std::cerr << "Could not load face detector model: " << model_path << '\n';
        return false;
    }

    capture.open(0, cv::CAP_ANY);
    if (!capture.isOpened())
    {
        std::cerr << "Could not open camera.\n";
        return false;
    }

    std::cout << "Camera: width=" << capture.get(cv::CAP_PROP_FRAME_WIDTH)
              << ", height=" << capture.get(cv::CAP_PROP_FRAME_HEIGHT) << '\n';
    return true;
}

void App::tracker_thread(cv::VideoCapture &capture)
{
    cv::Mat frame;
    while (!tracker_stop_source_.stop_requested())
    {
        if (!capture.read(frame) || frame.empty())
        {
            std::cerr << "Camera disconnected or returned an empty frame.\n";
            no_more_frames = true;
            break;
        }

        const std::optional<cv::Point2f> center = find_face(frame);
        if (center)
        {
            face_found = true;
            latest_frame = std::make_shared<const cv::Mat>(frame.clone());
            normalized_coordinates = NormalizedCoordinates{center->x, center->y};
        }
        else
        {
            face_found = false;
        }
    }
}

void App::run_camera()
{
    fps_meter FPS;
    std::jthread tracker_thread(&App::tracker_thread, this, std::ref(capture));
    while (true)
    {

        std::optional<cv::Point2f> center;
        const auto frame = latest_frame.load();
        cv::Mat result = frame ? *frame : cv::Mat::zeros(480, 640, CV_8UC3);
        if (face_found)
        {
            std::cout << "Face found at normalized coordinates: "
                      << normalized_coordinates.load().x << ", "
                      << normalized_coordinates.load().y << '\n';
            center = cv::Point2f(normalized_coordinates.load().x, normalized_coordinates.load().y);
            draw_cross_normalized(result, *center, 30);
        }
        else
        {
            std::cout << "No face detected.\n";
        }
        cv::imshow("Face detection", result);

        if (FPS.is_updated()) // display new value only once per interval (default = 1.0s)
            std::cout << "FPS: " << FPS.get() << std::endl;

        FPS.update();

        if (cv::pollKey() == 27)
            break;
    }

    tracker_stop_source_.request_stop();
}
void App::error_callback(int error, const char *description)
{
    fprintf(stderr, "Error: %s\n", description);
}
void APIENTRY App::gl_debug_callback(
    GLenum source,
    GLenum type,
    GLuint id,
    GLenum severity,
    GLsizei length,
    const GLchar *message,
    const void *userParam)
{
    std::cerr << "OpenGL debug message [" << id << "]: "
              << message << '\n';
}
void App::glfw_cursor_position_callback(GLFWwindow *window, double xpos, double ypos)
{
    auto *app = static_cast<App *>(glfwGetWindowUserPointer(window));
    if (!app)
        return;

    if (glfwGetInputMode(window, GLFW_CURSOR) == GLFW_CURSOR_DISABLED)
    {
        app->camera.ProcessMouseMovement(
            static_cast<float>(xpos - app->cursorLastX),
            static_cast<float>(app->cursorLastY - ypos));
    }
    app->cursorLastX = xpos;
    app->cursorLastY = ypos;
}
void App::glfw_scroll_callback(GLFWwindow *window, double xoffset, double yoffset)
{
    auto app = static_cast<App *>(glfwGetWindowUserPointer(window));
    if (!app)
        return;

    app->fov = std::clamp(app->fov - static_cast<float>(yoffset), 15.0f, 90.0f);
    app->update_projection_matrix();
}
void App::glfw_mouse_button_callback(GLFWwindow *window, int button, int action, int mods)
{
    auto *app = static_cast<App *>(glfwGetWindowUserPointer(window));
    if (!app || action != GLFW_PRESS)
        return;

    if (button == GLFW_MOUSE_BUTTON_LEFT && glfwGetInputMode(window, GLFW_CURSOR) == GLFW_CURSOR_NORMAL)
    {
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        glfwGetCursorPos(window, &app->cursorLastX, &app->cursorLastY);
    }
    else if (button == GLFW_MOUSE_BUTTON_RIGHT)
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
}
void App::glfw_framebuffer_size_callback(GLFWwindow *window, int width, int height)
{
    auto app = static_cast<App *>(glfwGetWindowUserPointer(window));
    if (!app)
        return;

    app->width = width;
    app->height = height;
    glViewport(0, 0, width, height);
    app->update_projection_matrix();
}
void App::glfw_key_callback(GLFWwindow *window, int key, int scancode, int action, int mods)
{
    auto *app = static_cast<App *>(glfwGetWindowUserPointer(window));
    if (!app || action != GLFW_PRESS)
        return;

    switch (key)
    {
    case GLFW_KEY_ESCAPE:
        if (glfwGetInputMode(window, GLFW_CURSOR) == GLFW_CURSOR_DISABLED)
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        else
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        break;
    case GLFW_KEY_V:
        app->is_vsync_on = !app->is_vsync_on;
        glfwSwapInterval(app->is_vsync_on ? 1 : 0);
        std::cout << "VSync: " << app->is_vsync_on << '\n';
        break;
    case GLFW_KEY_D:
        app->show_imgui = !app->show_imgui;
        break;
    case GLFW_KEY_F11:
        app->fullscreen_toggle_requested = true;
        break;
    default:
        break;
    }
}
void App::update_projection_matrix(void)
{
    if (width < 1 || height < 1)
        return;

    float ratio = static_cast<float>(width) / height;

    projection_matrix = glm::perspective(
        glm::radians(fov),
        ratio,               // Aspect Ratio. Depends on the size of your window.
        0.1f,                // Near clipping plane. Keep as big as possible, or you'll get precision issues.
        20000.0f             // Far clipping plane. Keep as little as possible.
    );
}

void App::toggle_fullscreen()
{
    if (glfwGetWindowMonitor(window))
    {
        const auto [x, y, width, height] = windowed_bounds;
        glfwSetWindowMonitor(window, nullptr, x, y, width, height, GLFW_DONT_CARE);
        if (windowed_maximized && !glfwGetWindowMonitor(window))
            glfwMaximizeWindow(window);
    }
    else
    {
        WindowBounds bounds{};
        glfwGetWindowPos(window, &bounds.x, &bounds.y);
        glfwGetWindowSize(window, &bounds.width, &bounds.height);

        GLFWmonitor *monitor = glfwGetPrimaryMonitor();
        long long largest_overlap = 0;
        int monitor_count = 0;
        GLFWmonitor **monitors = glfwGetMonitors(&monitor_count);
        for (int i = 0; i < monitor_count; ++i)
        {
            const GLFWvidmode *mode = glfwGetVideoMode(monitors[i]);
            if (!mode)
                continue;

            int x, y;
            glfwGetMonitorPos(monitors[i], &x, &y);
            const int overlap_width = std::max(0,
                                               std::min(bounds.x + bounds.width, x + mode->width) - std::max(bounds.x, x));
            const int overlap_height = std::max(0,
                                                std::min(bounds.y + bounds.height, y + mode->height) - std::max(bounds.y, y));
            const long long overlap = static_cast<long long>(overlap_width) * overlap_height;
            if (overlap > largest_overlap)
            {
                largest_overlap = overlap;
                monitor = monitors[i];
            }
        }

        const GLFWvidmode *mode = monitor ? glfwGetVideoMode(monitor) : nullptr;
        if (!mode)
            return;

        windowed_maximized = glfwGetWindowAttrib(window, GLFW_MAXIMIZED) == GLFW_TRUE;
        if (windowed_maximized)
        {
            // Save the normal bounds so the user can still unmaximize after returning.
            glfwRestoreWindow(window);
            glfwGetWindowPos(window, &bounds.x, &bounds.y);
            glfwGetWindowSize(window, &bounds.width, &bounds.height);
        }
        windowed_bounds = bounds;
        glfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
        if (windowed_maximized && !glfwGetWindowMonitor(window))
            glfwMaximizeWindow(window);
    }

    glfwSwapInterval(is_vsync_on ? 1 : 0);
}

void App::print_GLEW_info()
{
    const GLubyte *vendor = (const GLubyte *)glGetString(GL_VENDOR);

    if (vendor == nullptr)
        std::cout << "<Unknown>\n";
    else
        std::cout << "Vendor:" << vendor << '\n';

    const GLubyte *renderer = (const GLubyte *)glGetString(GL_RENDERER);

    if (renderer == nullptr)
        std::cout << "<Unknown>\n";
    else
        std::cout << "Renderer:" << renderer << '\n';

    const GLubyte *version = (const GLubyte *)glGetString(GL_VERSION);

    if (version == nullptr)
        std::cout << "<Unknown>\n";
    else
        std::cout << "Version:" << version << '\n';

    const GLubyte *shading_language_version = (const GLubyte *)glGetString(GL_SHADING_LANGUAGE_VERSION);

    if (shading_language_version == nullptr)
        std::cout << "<Unknown>\n";
    else
        std::cout << "Shading Language Version:" << shading_language_version << '\n';

    GLint gl_major_version;
    glGetIntegerv(GL_MAJOR_VERSION, &gl_major_version);

    std::cout << "Value of gl_major_version:" << gl_major_version << '\n';

    GLint gl_minor_version;
    glGetIntegerv(GL_MINOR_VERSION, &gl_minor_version);

    std::cout << "Value of gl_minor_version:" << gl_minor_version << '\n';

    GLint gl_context_profile_info;
    glGetIntegerv(GL_CONTEXT_PROFILE_MASK, &gl_context_profile_info);

    if (gl_context_profile_info & GL_CONTEXT_CORE_PROFILE_BIT)
    {
        std::cout << "We are using CORE profile\n";
    }
    else
    {
        if (gl_context_profile_info & GL_CONTEXT_COMPATIBILITY_PROFILE_BIT)
        {
            std::cout << "We are using COMPATIBILITY profile\n";
        }
        else
        {
            throw std::runtime_error("What??");
        }
    }

    GLint context_flags = 0;
    glGetIntegerv(GL_CONTEXT_FLAGS, &context_flags);

    if (context_flags & GL_CONTEXT_FLAG_FORWARD_COMPATIBLE_BIT)
        std::cout << "Forward-compatible context\n";

    if (context_flags & GL_CONTEXT_FLAG_DEBUG_BIT)
        std::cout << "Debug context\n";

    if (context_flags & GL_CONTEXT_FLAG_ROBUST_ACCESS_BIT)
        std::cout << "Robust access enabled\n";

    if (context_flags & GL_CONTEXT_FLAG_NO_ERROR_BIT)
        std::cout << "No-error context\n";
}

bool App::init()
{

    glfwSetErrorCallback(error_callback);
    if (!glfwInit())
        return false;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    window = glfwCreateWindow(640, 480, "OpenGL - FPS: measuring...", nullptr, nullptr);
    if (!window)
    {
        glfwTerminate();
        return false;
    }
    glfwSetWindowUserPointer(window, this);
    /* Make the window's context current */
    glfwMakeContextCurrent(window);

    // initialize GLEW
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK)
    {
        std::cerr << "Could not initialize GLEW.\n";
        return false;
    }
    glfwGetFramebufferSize(window, &width, &height);
    glViewport(0, 0, width, height);
    glEnable(GL_DEPTH_TEST);
    update_projection_matrix();
    // Allow OpenGL debug output
    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glDebugMessageCallback(gl_debug_callback, nullptr);
    // Register callbacks
    glfwSetKeyCallback(window, glfw_key_callback);

    glfwSetFramebufferSizeCallback(window, glfw_framebuffer_size_callback);
    glfwSetMouseButtonCallback(window, glfw_mouse_button_callback);
    glfwSetCursorPosCallback(window, glfw_cursor_position_callback);
    glfwSetScrollCallback(window, glfw_scroll_callback);
    glfwGetCursorPos(window, &cursorLastX, &cursorLastY);

    // vsync
    glfwSwapInterval(is_vsync_on ? 1 : 0);

    // print glew info of the current window
    print_GLEW_info();

    if (!init_assets() || !init_imgui())
        return false;

    glfwShowWindow(window);
    return true;
}

bool App::init_imgui()
{
    IMGUI_CHECKVERSION();
    imgui_context = ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();

    // Install the ImGui callbacks after GLFW's app callbacks so ImGui can chain them.
    if (!ImGui_ImplGlfw_InitForOpenGL(window, true) ||
        !ImGui_ImplOpenGL3_Init("#version 460 core") ||
        !ImGui_ImplOpenGL3_CreateDeviceObjects())
    {
        std::cerr << "Could not initialize ImGui.\n";
        return false;
    }
    return true;
}

bool App::init_assets()
{
    shader_library.emplace(
        "simple_shader",
        std::make_shared<ShaderProgram>(
            std::filesystem::path("resources/shaders/simple.vert"),
            std::filesystem::path("resources/shaders/simple.frag")));

    const std::filesystem::path filename = "resources/models/triangle.obj";
    if (!std::filesystem::exists(filename))
    {
        throw std::runtime_error("File does not exist: " + filename.string());
    }
    std::vector<vertex> vertices;
    std::vector<GLuint> indices;
    if (!loadOBJ(filename, vertices, indices))
    {
        throw std::runtime_error("Loading failed: " + filename.string());
    }
    auto triangle_mesh = std::make_shared<Mesh>(vertices, indices, GL_TRIANGLES);
    auto cube_mesh = std::make_shared<Mesh>(generateCube());
    auto shader = shader_library.at("simple_shader");

    auto triangle = std::make_shared<Model>(triangle_mesh, shader);
    triangle->position = glm::vec3(-0.55f, 0.0f, 0.0f);
    triangle->rotation = glm::vec3(0.0f, 20.0f, 0.0f);
    model_library.emplace("triangle", std::move(triangle));

    auto cube = std::make_shared<Model>(cube_mesh, shader);
    cube->position = glm::vec3(0.55f, -0.3f, 0.0f);
    cube->scale = glm::vec3(0.35f);
    model_library.emplace("cube", std::move(cube));

    return true;
}
int App::run()
{
    fps_meter FPS;
    bool has_fps_sample = false;
    glCullFace(GL_BACK);
    glEnable(GL_CULL_FACE);
    double previous_frame_time = glfwGetTime();
    /* Loop until the user closes the window */
    while (!glfwWindowShouldClose(window))
    {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        if (fullscreen_toggle_requested)
        {
            fullscreen_toggle_requested = false;
            toggle_fullscreen();
        }

        int framebuffer_width, framebuffer_height;
        glfwGetFramebufferSize(window, &framebuffer_width, &framebuffer_height);
        if (framebuffer_width == 0 || framebuffer_height == 0)
        {
            glfwWaitEvents();
            previous_frame_time = glfwGetTime();
            FPS.reset();
            continue;
        }

        const double current_frame_time = glfwGetTime();
        const float delta_time = static_cast<float>(current_frame_time - previous_frame_time);
        previous_frame_time = current_frame_time;
        camera.Position += camera.ProcessInput(window, delta_time);

        const auto shader = shader_library.at("simple_shader");
        shader->activate();
        shader->setUniform("uP_m", projection_matrix);
        shader->setUniform("uV_m", camera.GetViewMatrix());
        shader->setUniform("my_color", glm::vec4(1.0f));
        for (const auto &entry : model_library)
        {
            entry.second->draw();
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        if (show_imgui)
        {
            ImGui::SetNextWindowPos(ImVec2(10.0f, 10.0f));
            if (ImGui::Begin("Display", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoCollapse))
            {
                if (has_fps_sample)
                    ImGui::Text("FPS: %.1f", FPS.get());
                else
                    ImGui::TextUnformatted("FPS: measuring...");
                ImGui::Text("VSync: %s (V)", is_vsync_on ? "on" : "off");
                const bool cursor_captured =
                    glfwGetInputMode(window, GLFW_CURSOR) == GLFW_CURSOR_DISABLED;
                ImGui::TextUnformatted(cursor_captured
                                           ? "Right-click or Esc to release cursor"
                                           : "Left-click to capture cursor");
                ImGui::TextUnformatted("WASD move; Space/Ctrl ascend and descend");
                ImGui::TextUnformatted("Left Shift moves faster");
                ImGui::TextUnformatted("Mouse look while cursor is captured");
                ImGui::TextUnformatted("D toggles this panel");
                ImGui::TextUnformatted("F11 toggles fullscreen");
            }
            ImGui::End();
        }
        ImGui::Render();
        if (show_imgui)
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        /* Swap front and back buffers */
        glfwSwapBuffers(window);

        /* Poll for and process events */
        glfwPollEvents();

        // Measure FPS
        FPS.update();
        if (FPS.is_updated())
        {
            has_fps_sample = true;
            std::string title = "OpenGL - FPS: " + std::to_string(static_cast<int>(FPS.get()));
            glfwSetWindowTitle(window, title.c_str());
        }
    }

    return 0;
}

void App::draw_cross_normalized(
    cv::Mat &image,
    cv::Point2f center_normalized,
    int size)
{
    center_normalized.x = std::clamp(center_normalized.x, 0.0f, 1.0f);
    center_normalized.y = std::clamp(center_normalized.y, 0.0f, 1.0f);
    size = std::clamp(size, 1, std::min(image.cols, image.rows));

    cv::Point2f center_absolute(center_normalized.x * image.cols, center_normalized.y * image.rows);

    cv::Point2f p1(center_absolute.x - size / 2, center_absolute.y);
    cv::Point2f p2(center_absolute.x + size / 2, center_absolute.y);
    cv::Point2f p3(center_absolute.x, center_absolute.y - size / 2);
    cv::Point2f p4(center_absolute.x, center_absolute.y + size / 2);

    cv::line(image, p1, p2, CV_RGB(255, 0, 0), 3);
    cv::line(image, p3, p4, CV_RGB(255, 0, 0), 3);
}

std::optional<cv::Point2f> App::find_face(const cv::Mat &frame)
{
    face_detector->setInputSize(frame.size());

    cv::Mat faces;
    face_detector->detect(frame, faces);

    if (faces.empty())
        return std::nullopt;

    // Each row contains x, y, width, height, facial landmarks, and confidence.
    int largest_face_index = 0;
    float largest_area = 0.0f;

    for (int row = 0; row < faces.rows; ++row)
    {
        const float width = faces.at<float>(row, 2);
        const float height = faces.at<float>(row, 3);
        const float area = width * height;

        if (area > largest_area)
        {
            largest_area = area;
            largest_face_index = row;
        }
    }

    const float x = faces.at<float>(largest_face_index, 0);
    const float y = faces.at<float>(largest_face_index, 1);
    const float width = faces.at<float>(largest_face_index, 2);
    const float height = faces.at<float>(largest_face_index, 3);

    return cv::Point2f(
        (x + width / 2.0f) / static_cast<float>(frame.cols),
        (y + height / 2.0f) / static_cast<float>(frame.rows));
}

App::~App()
{
    if (window)
    {
        glfwMakeContextCurrent(window);
        if (imgui_context)
        {
            ImGui::SetCurrentContext(imgui_context);
            if (ImGui::GetIO().BackendRendererUserData)
                ImGui_ImplOpenGL3_Shutdown();
            if (ImGui::GetIO().BackendPlatformUserData)
                ImGui_ImplGlfw_Shutdown();
            ImGui::DestroyContext(imgui_context);
        }
        model_library.clear();
        shader_library.clear();
        glfwDestroyWindow(window);
        glfwTerminate();
    }

    if (capture.isOpened())
        capture.release();

    cv::destroyAllWindows();
}
