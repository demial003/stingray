#version 430 core

layout (location = 0) in vec3 aPos;

layout (std140, binding = 1) uniform Matrices
{
	mat4 projection;
	mat4 view;
};

out vec3 FragPos;

uniform mat4 model;

void main() {
  FragPos = vec3(model * vec4(aPos, 1.0));
  gl_Position = projection * view * vec4(FragPos, 1.0);
}
