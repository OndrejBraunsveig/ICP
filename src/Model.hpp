#pragma once

#include <filesystem>
#include <string>
#include <vector>
#include <memory>

#include <GL/glew.h>
#include <glm/glm.hpp>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/euler_angles.hpp>

#include "OBJLoader.hpp"
#include "Mesh.hpp"
#include "ShaderProgram.hpp"
#include "Texture.hpp"


class Model {
private:
    std::shared_ptr<Mesh> mesh;
    std::shared_ptr<ShaderProgram> shader;
    std::shared_ptr<Texture> texture;
    glm::mat4 model_mx = glm::identity<glm::mat4>();

public:
    // Transformations
    glm::vec3 position = glm::vec3(0.0f);
    glm::vec3 scale = glm::vec3(1.0f);
    glm::vec3 rotation = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f); // Yaw, pitch, roll = rot. along axes xyz (deg) = eulerAngles

    Model(const std::filesystem::path& filename,
        std::shared_ptr<ShaderProgram> shader,
        std::shared_ptr<Texture> texture = std::make_shared<Texture>()
    ):
        shader(shader),
        texture(texture)
    {
        std::vector<vertex> vertices;
        std::vector<GLuint> indices;
        load_OBJ(filename, vertices, indices);
        mesh = std::make_shared<Mesh>(vertices, indices, GL_TRIANGLES);
    }

   void setModelMatrix(glm::mat4 & m_m) {
        model_mx = m_m;
    }
    
    // Draw
    void draw() {
        shader->activate();
        // verify correct transformation order!
        model_mx = glm::translate(model_mx, position);
        model_mx = glm::scale(model_mx, glm::vec3(scale));
        glm::mat4 rotm = glm::yawPitchRoll(glm::radians(eA.y), glm::radians(eA.x), glm::radians(eA.z)); //yaw, pitch, roll
        model_mx = rotm * model_mx;
        
        shader->setUniform("u_model_mx", model_mx);

        texture->bind();
        shader->setUniform("tex0", 0);

        mesh->draw();
    }
};
