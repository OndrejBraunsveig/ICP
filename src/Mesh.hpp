#pragma once

#include <string>
#include <vector>
#include <utility> // std::exchange, std::move

#include <GL/glew.h>
#include <glm/glm.hpp> 
#include <glm/ext.hpp>

#include "assets.hpp"
#include "non_copyable.hpp"
#include "ShaderProgram.hpp"

class Mesh: private NonCopyable
{
public:
    // force attribute slots in shaders for all meshes, shaders etc.
    static constexpr GLuint attribute_location_position{0};
    static constexpr GLuint attribute_location_normal{1};
    static constexpr GLuint attribute_location_texture_coords{2};

    // No default constructor. RAII - if constructed, it will be correctly initialized
    // and can be rendered. OpenGL resources are guaranteed to be deallocated using destructor. 
    // Double-free errors are prevented by making class non-copyable (therefore 
    // double destruction of the same OpenGL buffer is prevented). 
    Mesh() = delete; 
    // Copy constructor and copy assign is deleted via inheritance from NonCopyable class
    
    // Move constructor is allowed - ownership is transferred
    Mesh(Mesh&& other) noexcept : 
        primitive_type_{other.primitive_type_},
        vertices_{std::move(other.vertices_)},
        indices_{std::move(other.indices_)},
        vao_{std::exchange(other.vao_, 0)},
        vbo_{std::exchange(other.vbo_, 0)},
        ebo_{std::exchange(other.ebo_, 0)}
    {}
    
    // Move assign is allowed - ownership is transferred
    Mesh& operator=(Mesh&& other) noexcept {
        if (this != &other) { // prevent self-assignment ( mesh = std::move(mesh);)
            
            // delete own resources (if any)
            glDeleteBuffers(1, &ebo_);
            glDeleteBuffers(1, &vbo_);
            glDeleteVertexArrays(1, &vao_);

            // Move from 'other'
            primitive_type_ = other.primitive_type_;
            vertices_ = std::move(other.vertices_);
            indices_ = std::move(other.indices_);

            // Move OpenGL names, assign zero in 'other'
            vao_ = std::exchange(other.vao_, 0);
            vbo_ = std::exchange(other.vbo_, 0);
            ebo_ = std::exchange(other.ebo_, 0);
        }
        return *this;
    }
    
    // Simple mesh constructor from vertices
    Mesh(std::vector<vertex> const &vertices, GLenum primitive_type) : primitive_type_{primitive_type},vertices_{vertices}
    {
        glCreateVertexArrays(1, &vao_);

        glVertexArrayAttribFormat(vao_, attribute_location_position, glm::vec3::length(), GL_FLOAT, GL_FALSE, offsetof(vertex, position));
        glVertexArrayAttribBinding(vao_, attribute_location_position, 0);
        glEnableVertexArrayAttrib(vao_, attribute_location_position);

        glVertexArrayAttribFormat(vao_, attribute_location_normal, glm::vec3::length(), GL_FLOAT, GL_FALSE, offsetof(vertex, normal));
        glVertexArrayAttribBinding(vao_, attribute_location_normal, 0);
        glEnableVertexArrayAttrib(vao_, attribute_location_normal);

        glVertexArrayAttribFormat(vao_, attribute_location_texture_coords, glm::vec2::length(), GL_FLOAT, GL_FALSE, offsetof(vertex, texCoords));
        glVertexArrayAttribBinding(vao_, attribute_location_texture_coords, 0);
        glEnableVertexArrayAttrib(vao_, attribute_location_texture_coords);

        glCreateBuffers(1, &vbo_);
        GLsizeiptr vbo_size = static_cast<GLsizeiptr>(vertices_.size() * sizeof(vertex));
        glNamedBufferData(vbo_, vbo_size, vertices_.data(), GL_STATIC_DRAW);

        glVertexArrayVertexBuffer(vao_, 0, vbo_, 0, sizeof(vertex));
    }
         
    // Mesh with indirect vertex addressing. 
    Mesh(std::vector<vertex> const &vertices, std::vector<GLuint> const &indices, GLenum primitive_type) :
        Mesh{vertices, primitive_type}
    {
        indices_ = indices;
    	glCreateBuffers(1, &ebo_);
    	GLsizeiptr ebo_size = static_cast<GLsizeiptr>(indices_.size() * sizeof(GLuint));
    	glNamedBufferData(ebo_, ebo_size, indices_.data(), GL_STATIC_DRAW);

    	glVertexArrayElementBuffer(vao_, ebo_); 
    }    

    void draw() {
        glBindVertexArray(vao_);
        
    	if (ebo_ == 0) {
    		glDrawArrays(primitive_type_, 0, vertices_.size());
    	} else {
    		glDrawElements(primitive_type_, indices_.size(), GL_UNSIGNED_INT, nullptr);
    	}
    }

    void draw(ShaderProgram& shader, const glm::mat4& model_matrix) {
        shader.setUniform("uM_m", model_matrix);
        draw();
    }

    ~Mesh() {
    	glDeleteBuffers(1, &ebo_);
    	glDeleteBuffers(1, &vbo_);
    	glDeleteVertexArrays(1, &vao_);
    };
private:
    // safe defaults
    GLenum primitive_type_{GL_POINTS}; 

    // keep the data
    std::vector<vertex> vertices_;
    std::vector<GLuint> indices_;

    // OpenGL buffer IDs
    // ID = 0 is reserved (i.e. uninitalized)
    GLuint vao_{0};
    GLuint vbo_{0};
    GLuint ebo_{0};
};
  