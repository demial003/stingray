#version 430 core

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoord;

layout (std140, binding = 1) uniform Matrices
{
	mat4 projection;
	mat4 view;
};

out vec3 Normal;
out vec3 FragPos;
out vec2 TexCoords;

uniform mat4 model;

void main() {
  FragPos = vec3(model * vec4(aPos, 1.0));
  Normal = mat3(transpose(inverse(model))) * aNormal;
  TexCoords = aTexCoord;
  gl_Position = projection * view * vec4(FragPos, 1.0);
}
