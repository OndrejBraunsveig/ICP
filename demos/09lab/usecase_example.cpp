#include <unordered_map>

#include "ShaderProgram.hpp"
#include "Mesh.hpp"
#include "Model.hpp"

class App {
    ...
private:

    // shared library of shaders for all models, automatic resource management 
    std::unordered_map<std::string, std::shared_ptr<ShaderProgram>> shader_library;

    // shared library of meshes for all models, automatic resource management 
    std::unordered_map<std::string, std::shared_ptr<Mesh>> mesh_library;
}

void App::init_assets(void) {
    // Notice: code is simplified - all moved to specific classes

    //(NEXT LECTURE) all shaders: load, compile, link, initialize params, place to library
    shader_library.emplace("simple_shader", std::make_shared<ShaderProgram>("path_to.vert","path_to.frag"));
    shader_library.emplace("rainbow", std::make_shared<ShaderProgram>("path_to.vert","rainbow.frag"));

    // mesh library: meshes, that can be shared by multiple models
    
    // simple meshes: can be generated during App start-up
    mesh_library.emplace("cube", std::make_shared<Mesh>(generateCube()));
    mesh_library.emplace("sphere_lowpoly", std::make_shared<Mesh>(generateSphere(4, 4)));
    mesh_library.emplace("sphere_highpoly", std::make_shared<Mesh>(generateSphere(8, 8)));
    
    // load mesh from .OBJ
    {
        std::filesystem::path filename = "resources/models/my_model.OBJ"; // or loaded from JSON etc...
        
        if (!std::filesystem::exists(filename)) {
            throw std::runtime_error("File does not exist: " + filename.string());
        } else {
            std::vector <vertex> & vertices;  
            std::vector <GLuint>& indices;
            if (!loadOBJ(filename, vertices, indices)) {
                throw std::runtime_error("Loading failed: " + filename.string());
            }
            
            mesh_library.emplace("loadedFromFile", std::make_shared<Mesh>(vertices,indices,GL_TRIANGLES));
        }
    }
}


App::init() {
    ...
    init();
    init_assets(); // first init OpenGL, THAN init assets: valid context MUST exist  
}   

App::run() {

    glm::vec4 my_rgba = ...

    // set shader uniforms once (if all models use same shader),
    // or store it as per Model-instance data if it differs 
    auto current_shader = shader_library.at("simple_shader"); 

    while(!glfwWindowShouldClose(window))
    {
        auto now = glfwGetTime();
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);       
        ...
        
        current_shader->setUniform("my_color", my_rgba);
        
        // draw all in the scene
        for (auto const& mesh : mesh_library) {
            mesh.draw();
        }
 
        ...
        // end of frame
        glfwSwapBuffers();
    }
}

App::~App() {
    // clean-up
    ...
        
    std::cout << "Bye...\n";
}