#pragma once

#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>
#include <memory>
#include <utility>

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif
#include <glm/gtx/euler_angles.hpp>

#include "OBJloader.hpp"
#include "Mesh.hpp"
#include "ShaderProgram.hpp"
#include "Texture.hpp"


class Model {
private:
    std::shared_ptr<Mesh> mesh;
    std::shared_ptr<ShaderProgram> shader;
    std::shared_ptr<Texture> texture;

public:
    glm::vec3 position{0.0f};
    glm::vec3 rotation{0.0f};
    glm::vec3 scale{1.0f};

    Model(const std::filesystem::path& filename,
        std::shared_ptr<ShaderProgram> shader,
        std::shared_ptr<Texture> texture = nullptr
    ):
        shader(std::move(shader)),
        texture(std::move(texture))
    {
        std::vector<vertex> vertices;
        std::vector<GLuint> indices;
        if (!loadOBJ(filename, vertices, indices))
            throw std::runtime_error("Loading failed: " + filename.string());
        mesh = std::make_shared<Mesh>(vertices, indices, GL_TRIANGLES);
    }

    Model(
        std::shared_ptr<Mesh> mesh,
        std::shared_ptr<ShaderProgram> shader,
        std::shared_ptr<Texture> texture = nullptr
    ):
        mesh(std::move(mesh)),
        shader(std::move(shader)),
        texture(std::move(texture))
    {
    }
    
    void draw() {
        shader->activate();
        glm::mat4 model_matrix{1.0f};
        model_matrix = glm::translate(model_matrix, position);
        model_matrix *= glm::yawPitchRoll(
            glm::radians(rotation.y),
            glm::radians(rotation.x),
            glm::radians(rotation.z));
        model_matrix = glm::scale(model_matrix, scale);

        if (texture)
        {
            texture->bind();
            shader->setUniform("tex0", 0);
        }

        mesh->draw(*shader, model_matrix);
    }
};
