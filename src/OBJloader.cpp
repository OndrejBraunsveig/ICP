#include <array>
#include <charconv>
#include <fstream>
#include <sstream>
#include <iostream>
#include <limits>
#include <optional>
#include <vector>
#include <string>
#include <string_view>
#include <system_error>
#include <filesystem>
#include <algorithm>

#include <GL/glew.h> 
#include <glm/glm.hpp>

#include "OBJloader.hpp"

namespace {
struct FaceVertex
{
    std::size_t position_index;
    std::optional<std::size_t> texture_index;
    std::optional<std::size_t> normal_index;
};

std::optional<std::size_t> parse_obj_index(std::string_view text, std::size_t count)
{
    if (text.empty())
        return std::nullopt;

    std::size_t index = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), index);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size() ||
        index == 0 || index > count)
    {
        return std::nullopt;
    }

    return index - 1;
}

std::optional<FaceVertex> parse_face_vertex(
    const std::string& text,
    std::size_t position_count,
    std::size_t texture_count,
    std::size_t normal_count)
{
    const std::size_t first_slash = text.find('/');
    const std::string_view position_text(text.data(),
        first_slash == std::string::npos ? text.size() : first_slash);
    const auto position_index = parse_obj_index(position_text, position_count);
    if (!position_index)
        return std::nullopt;

    FaceVertex result{*position_index, std::nullopt, std::nullopt};
    if (first_slash == std::string::npos)
        return result;

    const std::size_t second_slash = text.find('/', first_slash + 1);
    const std::size_t texture_end =
        second_slash == std::string::npos ? text.size() : second_slash;
    const std::string_view texture_text(
        text.data() + first_slash + 1, texture_end - first_slash - 1);
    if (!texture_text.empty())
    {
        result.texture_index = parse_obj_index(texture_text, texture_count);
        if (!result.texture_index)
            return std::nullopt;
    }

    if (second_slash != std::string::npos)
    {
        const std::string_view normal_text(
            text.data() + second_slash + 1, text.size() - second_slash - 1);
        if (normal_text.find('/') != std::string_view::npos)
            return std::nullopt;
        if (!normal_text.empty())
        {
            result.normal_index = parse_obj_index(normal_text, normal_count);
            if (!result.normal_index)
                return std::nullopt;
        }
    }

    return result;
}
}

bool loadOBJ(const std::filesystem::path& filename,
             std::vector<vertex>& vertices,
             std::vector<GLuint>& indices)
{
    std::cout << "Loading OBJ: " << filename << std::endl;

    std::vector<glm::vec3> temp_vertices;
    std::vector<glm::vec2> temp_uvs;
    std::vector<glm::vec3> temp_normals;

    vertices.clear();
    indices.clear();

    std::ifstream file(filename);
    if (!file.is_open()) {
        std::cerr << "Impossible to open the file!\n";
        return false;
    }

    std::string line;
    while (std::getline(file, line)) {
        std::istringstream iss(line);
        std::string header;
        iss >> header;

        if (header == "v") {
            glm::vec3 vertex;
            iss >> vertex.x >> vertex.y >> vertex.z;
            temp_vertices.push_back(vertex);
        }
        else if (header == "vt") {
            glm::vec2 uv;
            iss >> uv.x >> uv.y;
            temp_uvs.push_back(uv);
        }
        else if (header == "vn") {
            glm::vec3 normal;
            iss >> normal.x >> normal.y >> normal.z;
            temp_normals.push_back(normal);
        }
        else if (header == "f") {
            std::vector<FaceVertex> face_vertices;
            std::string face_token;
            while (iss >> face_token)
            {
                if (!face_token.empty() && face_token.front() == '#')
                    break;

                const auto face_vertex = parse_face_vertex(
                    face_token,
                    temp_vertices.size(),
                    temp_uvs.size(),
                    temp_normals.size());
                if (!face_vertex)
                {
                    std::cerr << "Invalid face vertex in OBJ: " << face_token << '\n';
                    return false;
                }
                face_vertices.push_back(*face_vertex);
            }

            if (face_vertices.size() != 3 && face_vertices.size() != 4)
            {
                std::cerr << "OBJ faces must contain three or four vertices.\n";
                return false;
            }

            for (std::size_t triangle = 0; triangle < face_vertices.size() - 2; ++triangle)
            {
                const std::array<std::size_t, 3> corners{
                    0, triangle + 1, triangle + 2};
                const glm::vec3& point0 =
                    temp_vertices[face_vertices[corners[0]].position_index];
                const glm::vec3& point1 =
                    temp_vertices[face_vertices[corners[1]].position_index];
                const glm::vec3& point2 =
                    temp_vertices[face_vertices[corners[2]].position_index];

                const bool needs_face_normal = std::any_of(
                    corners.begin(), corners.end(),
                    [&face_vertices](std::size_t corner) {
                        return !face_vertices[corner].normal_index;
                    });

                glm::vec3 face_normal(0.0f);
                if (needs_face_normal)
                {
                    const glm::vec3 normal =
                        glm::cross(point1 - point0, point2 - point0);
                    if (glm::dot(normal, normal) <= std::numeric_limits<float>::epsilon())
                    {
                        std::cerr << "Cannot calculate a normal for a degenerate OBJ triangle.\n";
                        return false;
                    }
                    face_normal = glm::normalize(normal);
                }

                for (const std::size_t corner : corners)
                {
                    const FaceVertex& face_vertex = face_vertices[corner];
                    vertex current_vertex{};
                    current_vertex.position = temp_vertices[face_vertex.position_index];
                    current_vertex.texCoords = face_vertex.texture_index
                        ? temp_uvs[*face_vertex.texture_index]
                        : glm::vec2(0.0f);
                    current_vertex.normal = face_vertex.normal_index
                        ? temp_normals[*face_vertex.normal_index]
                        : face_normal;

                    // Avoid duplicate vertices
                    const auto it = std::find(vertices.begin(), vertices.end(), current_vertex);

                    GLuint current_index;
                    if (it == vertices.end())
                    {
                        vertices.push_back(current_vertex);
                        current_index = static_cast<GLuint>(vertices.size() - 1);
                    }
                    else
                    {
                        current_index = static_cast<GLuint>(
                            std::distance(vertices.begin(), it));
                    }

                    indices.push_back(current_index);
                }
            }
        }
    }

    std::cout << "OBJ loaded: " << filename << std::endl;
    return true;
}



