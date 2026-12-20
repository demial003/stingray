#include "imgui.h"
#include <glad/glad.h>

#include <GLFW/glfw3.h>

#include <iostream>
#include <string>

#include <random>
#include <stb/stb_image.h>

#include <physics/particle.h>
#include <physics/pworld.h>

#include <renderer/camera.h>
#include <renderer/mesh.h>
#include <renderer/model.h>
#include <renderer/shader.h>

#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>
#include <imgui.h>

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

extern "C" const char *__lsan_default_suppressions() {
  return "leak:libnvidia-glcore\n"
         "leak:libGLX\n"
         "leak:libglfw\n";
}

float initialTheta = glm::radians(100.0f);

bool showWireframe = false;
bool toggleCursor = false;

float cylHeight = 5.0f;

stingray::renderer::Mesh lightSphere;

stingray::renderer::Mesh sphere;
stingray::renderer::Mesh cylinder;
stingray::renderer::Mesh grid;

stingray::renderer::Mesh ocean;
stingray::renderer::Mesh skybox;

unsigned int uboMatrices;
unsigned int rbo;
unsigned int fbo;
unsigned int quadVAO, quadVBO;
unsigned int fbColorBuffer;
int fbWidth, fbHeight;

stingray::physics::Vec3 GRAVITY(0.0, -9.81, 0.0);

struct Bob {
  stingray::physics::Particle particle;
};

struct Rod {
  stingray::physics::Particle particle;
  stingray::physics::ParticleRod rod;
};

Bob b;
Rod r;

const unsigned int SCR_WIDTH = 1600;
const unsigned int SCR_HEIGHT = 900;

stingray::renderer::Camera camera(glm::vec3(5.0f, -5.0f, 0.0f));

float lastX = SCR_WIDTH / 2.0;
float lastY = SCR_HEIGHT / 2.0;
bool firstMouse = true;

float deltaTime = 0.0f;
float lastFrame = 0.0f;

unsigned int whiteTex;
unsigned int cubeMap;
unsigned int irradianceMap;
unsigned int brdfLUTTexture;
unsigned int prefilterMap;

void drawBob(stingray::physics::Vec3 position,
             stingray::renderer::Shader &shader) {
  glm::mat4 model(1.0f);
  model = glm::translate(model, glm::vec3(position.x, position.y, position.z));
  model = glm::scale(model, glm::vec3(0.8f));

  shader.setMat4("model", model);

  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, whiteTex);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, whiteTex);

  sphere.Draw(shader);
}

void drawRod(stingray::physics::Vec3 rPos, stingray::physics::Vec3 bPos,
             stingray::renderer::Shader &shader) {
  stingray::physics::Vec3 dir = rPos - bPos;
  dir.normalize();
  float theta = dir.dotProduct(stingray::physics::Vec3(0, 1, 0));
  theta = acosf(theta);

  glm::vec3 axis =
      -glm::cross(glm::vec3(dir.x, dir.y, dir.z), glm::vec3(0, 1, 0));

  glm::mat4 model(1.0f);
  model = glm::translate(model, glm::vec3(rPos.x, rPos.y, rPos.z));
  if (glm::length(axis) > 1e-6f) {
    model = glm::rotate(model, theta, axis);
  }
  model = glm::scale(model, glm::vec3(0.1f, 1.0f, 0.1f));

  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, whiteTex);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, whiteTex);

  shader.setMat4("model", model);
  cylinder.Draw(shader);
};

void setupFramebufferTexture() {
  float quadVertices[] = {-1.0f, 1.0f,  0.0f, 1.0f, -1.0f, -1.0f, 0.0f, 0.0f,
                          1.0f,  -1.0f, 1.0f, 0.0f, -1.0f, 1.0f,  0.0f, 1.0f,
                          1.0f,  -1.0f, 1.0f, 0.0f, 1.0f,  1.0f,  1.0f, 1.0f};

  glGenVertexArrays(1, &quadVAO);
  glGenBuffers(1, &quadVBO);
  glBindVertexArray(quadVAO);
  glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
  glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), &quadVertices,
               GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)0);
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                        (void *)(2 * sizeof(float)));
}

void framebuffer_size_callback(GLFWwindow *window, int width, int height) {
  if (!glfwWindowShouldClose(window)) {
    glViewport(0, 0, width, height);
  }
}

void scroll_callback(GLFWwindow *window, double xoffset, double yoffset) {
  camera.processMouseScroll(static_cast<float>(yoffset));
}

void key_callback(GLFWwindow *window, int key, int scancode, int action,
                  int mods) {
  using namespace stingray::renderer;
  if (action != GLFW_PRESS)
    return;
  if (key == GLFW_KEY_ESCAPE) {
    glfwSetWindowShouldClose(window, true);
  }

  if (key == GLFW_KEY_LEFT_CONTROL) {
    camera.toggle();
    if (!toggleCursor) {
      glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
      toggleCursor = true;
    } else {
      glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
      toggleCursor = false;
    }
  }

  if (key == GLFW_KEY_TAB) {
    if (!showWireframe) {
      glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
      showWireframe = true;
    } else {
      glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
      showWireframe = false;
    }
  }
}
void mouse_callback(GLFWwindow *window, double xPosIn, double yPosIn) {
  float xpos = static_cast<float>(xPosIn);
  float ypos = static_cast<float>(yPosIn);

  if (firstMouse) {
    lastX = xpos;
    lastY = ypos;
    firstMouse = false;
  }

  float xoffset = xpos - lastX;
  float yoffset = lastY - ypos;

  lastX = xpos;
  lastY = ypos;

  camera.processMouseMovement(xoffset, yoffset);
}

GLenum glCheckError_(const char *file, int line) {
  GLenum errorCode;
  while ((errorCode = glGetError()) != GL_NO_ERROR) {
    std::string error;
    switch (errorCode) {
    case GL_INVALID_ENUM:
      error = "INVALID_ENUM";
      break;
    case GL_INVALID_VALUE:
      error = "INVALID_VALUE";
      break;
    case GL_INVALID_OPERATION:
      error = "INVALID_OPERATION";
      break;
    case GL_STACK_OVERFLOW:
      error = "STACK_OVERFLOW";
      break;
    case GL_STACK_UNDERFLOW:
      error = "STACK_UNDERFLOW";
      break;
    case GL_OUT_OF_MEMORY:
      error = "OUT_OF_MEMORY";
      break;
    case GL_INVALID_FRAMEBUFFER_OPERATION:
      error = "INVALID_FRAMEBUFFER_OPERATION";
      break;
    }
    std::cout << error << " | " << file << " (" << line << ")" << std::endl;
  }
  return errorCode;
}
#define glCheckError() glCheckError_(__FILE__, __LINE__)

void APIENTRY glDebugOutput(GLenum source, GLenum type, unsigned int id,
                            GLenum severity, GLsizei length,
                            const char *message, const void *userParam) {

  return;
  if (id == 131169 || id == 131185 || id == 131218 || id == 131204)
    return;

  std::cout << "---------------" << std::endl;
  std::cout << "Debug message (" << id << "): " << message << std::endl;

  switch (source) {
  case GL_DEBUG_SOURCE_API:
    std::cout << "Source: API";
    break;
  case GL_DEBUG_SOURCE_WINDOW_SYSTEM:
    std::cout << "Source: Window System";
    break;
  case GL_DEBUG_SOURCE_SHADER_COMPILER:
    std::cout << "Source: Shader Compiler";
    break;
  case GL_DEBUG_SOURCE_THIRD_PARTY:
    std::cout << "Source: Third Party";
    break;
  case GL_DEBUG_SOURCE_APPLICATION:
    std::cout << "Source: Application";
    break;
  case GL_DEBUG_SOURCE_OTHER:
    std::cout << "Source: Other";
    break;
  }
  std::cout << std::endl;

  switch (type) {
  case GL_DEBUG_TYPE_ERROR:
    std::cout << "Type: Error";
    break;
  case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR:
    std::cout << "Type: Deprecated Behaviour";
    break;
  case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR:
    std::cout << "Type: Undefined Behaviour";
    break;
  case GL_DEBUG_TYPE_PORTABILITY:
    std::cout << "Type: Portability";
    break;
  case GL_DEBUG_TYPE_PERFORMANCE:
    std::cout << "Type: Performance";
    break;
  case GL_DEBUG_TYPE_MARKER:
    std::cout << "Type: Marker";
    break;
  case GL_DEBUG_TYPE_PUSH_GROUP:
    std::cout << "Type: Push Group";
    break;
  case GL_DEBUG_TYPE_POP_GROUP:
    std::cout << "Type: Pop Group";
    break;
  case GL_DEBUG_TYPE_OTHER:
    std::cout << "Type: Other";
    break;
  }
  std::cout << std::endl;

  switch (severity) {
  case GL_DEBUG_SEVERITY_HIGH:
    std::cout << "Severity: high";
    break;
  case GL_DEBUG_SEVERITY_MEDIUM:
    std::cout << "Severity: medium";
    break;
  case GL_DEBUG_SEVERITY_LOW:
    std::cout << "Severity: low";
    break;
  case GL_DEBUG_SEVERITY_NOTIFICATION:
    std::cout << "Severity: notification";
    break;
  }
  std::cout << std::endl;
  std::cout << std::endl;
}

void processInput(GLFWwindow *window) {
  using namespace stingray::renderer;

  if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
    camera.processKeyboard(FORWARD, deltaTime);
  if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
    camera.processKeyboard(BACKWARD, deltaTime);
  if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
    camera.processKeyboard(LEFT, deltaTime);
  if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
    camera.processKeyboard(RIGHT, deltaTime);
  if (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS)
    camera.processKeyboard(DOWN, deltaTime);
  if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS)
    camera.processKeyboard(UP, deltaTime);
}
void renderScene(stingray::renderer::Shader &shader, int fbWidth,
                 int fbHeight) {

  drawRod(r.particle.getPosition(), b.particle.getPosition(), shader);
  drawBob(b.particle.getPosition(), shader);
}

unsigned int loadCubemap(std::vector<std::string> &faces) {
  unsigned int textureID;
  glGenTextures(1, &textureID);
  glBindTexture(GL_TEXTURE_CUBE_MAP, textureID);

  int width, height, nrChannels;
  for (unsigned int i = 0; i < faces.size(); i++) {
    float *data = stbi_loadf(faces[i].c_str(), &width, &height, &nrChannels, 0);
    if (data) {
      glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, width,
                   height, 0, GL_RGB, GL_FLOAT, data);
      stbi_image_free(data);
    } else {
      std::cout << "Cubemap tex failed to load at path: " << faces[i]
                << std::endl;
      stbi_image_free(data);
    }
  }
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER,
                  GL_LINEAR_MIPMAP_LINEAR);
  glGenerateMipmap(GL_TEXTURE_CUBE_MAP);

  return textureID;
}

int main(void) {
  GLFWwindow *window;
  glfwInit();
#ifdef __APPLE__
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
#else
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
#endif
  glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
  glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, true);

  window = glfwCreateWindow(SCR_WIDTH, SCR_HEIGHT, "pendulum-sim", NULL, NULL);
  if (window == nullptr) {
    std::cout << "Failed to open glfw window\n";
    glfwTerminate();
    return -1;
  }

  glfwMakeContextCurrent(window);
  glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
  glfwSetFramebufferSizeCallback(window, framebuffer_size_callback);
  glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
  glfwSetScrollCallback(window, scroll_callback);
  glfwSetCursorPosCallback(window, mouse_callback);
  glfwSetKeyCallback(window, key_callback);

  if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
    std::cout << "Failed to initialize glad\n";
    return -1;
  }

  int flags;
  glGetIntegerv(GL_CONTEXT_FLAGS, &flags);
  if (flags & GL_CONTEXT_FLAG_DEBUG_BIT) {
    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glDebugMessageCallback(glDebugOutput, nullptr);
    glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, nullptr,
                          GL_TRUE);
  }

  glGenBuffers(1, &uboMatrices);
  glBindBuffer(GL_UNIFORM_BUFFER, uboMatrices);
  glBufferData(GL_UNIFORM_BUFFER, 2 * sizeof(glm::mat4), NULL, GL_STATIC_DRAW);
  glBindBuffer(GL_UNIFORM_BUFFER, 0);
  glBindBufferRange(GL_UNIFORM_BUFFER, 1, uboMatrices, 0,
                    2 * sizeof(glm::mat4));
  glCheckError();

  glGenFramebuffers(1, &fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);

  glGenTextures(1, &fbColorBuffer);
  glBindTexture(GL_TEXTURE_2D, fbColorBuffer);

  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, fbWidth, fbHeight, 0, GL_RGB,
               GL_UNSIGNED_BYTE, NULL);

  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                         fbColorBuffer, 0);
  glBindTexture(GL_TEXTURE_2D, 0);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                         fbColorBuffer, 0);

  glGenRenderbuffers(1, &rbo);
  glBindRenderbuffer(GL_RENDERBUFFER, rbo);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, fbWidth,
                        fbHeight);
  glBindRenderbuffer(GL_RENDERBUFFER, 0);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                            GL_RENDERBUFFER, rbo);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    std::cout << "ERROR::FRAMEBUFFER:: Framebuffer is not complete!"
              << std::endl;
  glBindFramebuffer(GL_FRAMEBUFFER, 0);

  glGenTextures(1, &irradianceMap);
  glBindTexture(GL_TEXTURE_CUBE_MAP, irradianceMap);
  for (unsigned int i = 0; i < 6; ++i) {
    glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, 32, 32, 0,
                 GL_RGB, GL_FLOAT, nullptr);
  }
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

  glGenTextures(1, &prefilterMap);
  glBindTexture(GL_TEXTURE_CUBE_MAP, prefilterMap);
  for (unsigned int i = 0; i < 6; ++i) {
    glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGB16F, 128, 128, 0,
                 GL_RGB, GL_FLOAT, nullptr);
  }
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER,
                  GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glGenerateMipmap(GL_TEXTURE_CUBE_MAP);

  glGenTextures(1, &brdfLUTTexture);

  glBindTexture(GL_TEXTURE_2D, brdfLUTTexture);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, 512, 512, 0, GL_RG, GL_FLOAT, 0);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

  glViewport(0, 0, fbWidth, fbHeight);
  glCullFace(GL_BACK);
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LEQUAL);
  glEnable(GL_CULL_FACE);
  // glCheckError();

#if __APPLE__
  stingray::renderer::Shader shader("../shaders-mac/shader.vert",
                                    "../shaders-mac/shader.frag");
  stingray::renderer::Shader lightShader("../shaders-mac/lightShader.vert",
                                         "../shaders-mac/lightShader.frag");
  stingray::renderer::Shader gridShader("../shaders-mac/grid.vert",
                                        "../shaders-mac/grid.frag");
  stingray::renderer::Shader oceanShader("../shaders-mac/ocean.vert",
                                         "../shaders-mac/ocean.frag");
  stingray::renderer::Shader skyboxShader("../shaders-mac/cubemap.vert",
                                          "../shaders-mac/skybox.frag");
#else
  stingray::renderer::Shader shader("../shaders/shader.vert",
                                    "../shaders/shader.frag");
  stingray::renderer::Shader lightShader("../shaders/lightShader.vert",
                                         "../shaders/lightShader.frag");
  stingray::renderer::Shader gridShader("../shaders/grid.vert",
                                        "../shaders/grid.frag");
  stingray::renderer::Shader oceanShader("../shaders/ocean.vert",
                                         "../shaders/ocean.frag");
  stingray::renderer::Shader skyboxShader("../shaders/cubemap.vert",
                                          "../shaders/skybox.frag");
  stingray::renderer::Shader irradianceShader("../shaders/cubemap.vert",
                                              "../shaders/irradiance.frag");
  stingray::renderer::Shader prefilterShader("../shaders/cubemap.vert",
                                             "../shaders/prefilter.frag");
  stingray::renderer::Shader brdfShader("../shaders/framebuffer.vert",
                                        "../shaders/brdfShader.frag");
  stingray::renderer::Shader frameBufferShader("../shaders/framebuffer.vert",
                                               "../shaders/framebuffer.frag");
#endif

  stingray::physics::ParticleWorld world(2, 4);

  sphere.genSphere(100, 100);
  cylinder.genCylinder(100, cylHeight);
  lightSphere.genSphere(10, 10);
  grid.genQuad(100, 100);
  ocean.genQuad(512, 512);
  skybox.genCube();
  // glCheckError();

  std::vector<std::string> faces{"../assets/Standard-Cube-Map/px.hdr",
                                 "../assets/Standard-Cube-Map/nx.hdr",
                                 "../assets/Standard-Cube-Map/py.hdr",
                                 "../assets/Standard-Cube-Map/ny.hdr",
                                 "../assets/Standard-Cube-Map/pz.hdr",
                                 "../assets/Standard-Cube-Map/nz.hdr"};
  cubeMap = loadCubemap(faces);

  irradianceShader.use();
  irradianceShader.setInt("envMap", 0);

  prefilterShader.use();
  prefilterShader.setInt("envMap", 0);
  prefilterShader.setFloat("roughness", 0.28);

  glm::mat4 captureProj =
      glm::perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
  glm::vec3 o(0.0f);
  glm::mat4 captureViews[] = {
      glm::lookAt(o, glm::vec3(1, 0, 0), glm::vec3(0, -1, 0)),
      glm::lookAt(o, glm::vec3(-1, 0, 0), glm::vec3(0, -1, 0)),
      glm::lookAt(o, glm::vec3(0, 1, 0), glm::vec3(0, 0, 1)),
      glm::lookAt(o, glm::vec3(0, -1, 0), glm::vec3(0, 0, -1)),
      glm::lookAt(o, glm::vec3(0, 0, 1), glm::vec3(0, -1, 0)),
      glm::lookAt(o, glm::vec3(0, 0, -1), glm::vec3(0, -1, 0))};

  unsigned int captureFBO;
  glGenFramebuffers(1, &captureFBO);
  glBindFramebuffer(GL_FRAMEBUFFER, captureFBO);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

  prefilterShader.use();
  prefilterShader.setInt("environmentMap", 0);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_CUBE_MAP, cubeMap);

  glBindBuffer(GL_UNIFORM_BUFFER, uboMatrices);
  glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(glm::mat4),
                  glm::value_ptr(captureProj));

  const int mipLevels = 5;
  for (int mip = 0; mip < mipLevels; ++mip) {
    int size = 128 >> mip;
    glViewport(0, 0, size, size);
    float roughness =
        static_cast<float>(mip) / static_cast<float>(mipLevels - 1);
    prefilterShader.setFloat("roughness", roughness);

    for (int i = 0; i < 6; ++i) {
      glBufferSubData(GL_UNIFORM_BUFFER, sizeof(glm::mat4), sizeof(glm::mat4),
                      glm::value_ptr(captureViews[i]));
      glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                             GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, prefilterMap,
                             mip);
      skybox.Draw(prefilterShader);
    }
  }
  irradianceShader.use();
  irradianceShader.setInt("envMap", 0);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_CUBE_MAP, cubeMap);
  glViewport(0, 0, 32, 32);

  for (int i = 0; i < 6; ++i) {
    glBufferSubData(GL_UNIFORM_BUFFER, sizeof(glm::mat4), sizeof(glm::mat4),
                    glm::value_ptr(captureViews[i]));
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, irradianceMap,
                           0);
    skybox.Draw(irradianceShader);
  }

  glBindTexture(GL_TEXTURE_CUBE_MAP, prefilterMap);
  glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, mipLevels - 1);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);

  setupFramebufferTexture();

  glBindFramebuffer(GL_FRAMEBUFFER, captureFBO);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                         brdfLUTTexture, 0);

  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    std::cout << "BRDF LUT FBO incomplete\n";

  glViewport(0, 0, 512, 512);
  brdfShader.use();
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glBindVertexArray(quadVAO);
  glDrawArrays(GL_TRIANGLES, 0, 6);

  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glEnable(GL_CULL_FACE);
  glViewport(0, 0, fbWidth, fbHeight);

  r.rod.particle[0] = &r.particle;
  r.rod.particle[1] = &b.particle;

  r.rod.length = cylHeight;
  world.getParticles().push_back(&b.particle);
  world.getParticles().push_back(&r.particle);
  world.getContactGenerators().push_back(&r.rod);

  b.particle.setPosition(cylHeight * sinf(initialTheta),
                         cylHeight + -cylHeight * cosf(initialTheta), 0.0f);
  b.particle.setMass(1.0f);
  b.particle.damping = 0.99f;
  b.particle.setAcceleration(GRAVITY);

  r.particle.setPosition(0.0, cylHeight, 0.0);
  r.particle.setInverseMass(0);
  r.particle.damping = 0.99f;

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;

  ImGui_ImplGlfw_InitForOpenGL(window, true);

  ImGui_ImplOpenGL3_Init();

  stbi_set_flip_vertically_on_load(true);
  // stingray::renderer::Model bag("../assets/backpack.obj");

  glGenTextures(1, &whiteTex);
  glBindTexture(GL_TEXTURE_2D, whiteTex);
  unsigned char whitePixel[] = {255, 255, 255, 255};
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE,
               whitePixel);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  // glCheckError();

  float scale = 170.0;
  float shininess = 72.0f;
  float baseWavelength = 32.0;
  float speed = 1.0;
  float baseAmplitude = 1.1;
  float steepness = 0.8;
  float windAngle = glm::radians(150.0);
  float freqRatio = 1.175;
  float ampRatio = 0.83;

  glm::vec3 lightPos(78.0f, 15.0f, 64.0f);
  glm::vec3 lightAmbient(0.0f, 0.075f, 0.15f);
  glm::vec3 lightDiffuse(0.0f, 0.075f, 0.15f);
  glm::vec3 lightSpecular(1.0f, 0.929, 0.884f);

  int numWaves = 64;
  const int maxWaves = 64;

  std::mt19937 rng(34524);
  std::uniform_real_distribution<float> logDist(std::log(0.5), std::log(2.0f));
  std::uniform_real_distribution<float> angleDist(0.0f, 0.65 * 3.14159f);

  struct WaveCpu {
    float lenRatio;
    float angleOffset;
  };

  WaveCpu waves[maxWaves];

  for (auto &w : waves) {
    w.angleOffset = angleDist(rng);
  }

  glm::mat4 view = glm::mat4(1.0f);
  glm::mat4 projection = glm::mat4(1.0f);

  while (!glfwWindowShouldClose(window)) {
    float currentFrame = glfwGetTime();
    deltaTime = currentFrame - lastFrame;
    lastFrame = currentFrame;

    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glEnable(GL_DEPTH_TEST);

    processInput(window);

    // TODO fix physics when camera moves the pendulum follows

    b.particle.setAcceleration(GRAVITY);
    world.startFrame();
    world.runPhysics(1.0 / 60.0);

    glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    ImGuiIO &io = ImGui::GetIO();
    ImGui::Text("FPS: %.1f (%.3f ms/frame)", io.Framerate,
                1000.0f / io.Framerate);

    ImGui::Begin("geometry params");
    ImGui::SliderFloat("scale", &scale, 1.0f, 500.0f, "%.2f");
    ImGui::SliderFloat("wavelength", &baseWavelength, 0.0f, 50.0f, "%.2f");
    ImGui::SliderFloat("amplitude", &baseAmplitude, 0.0f, 10.0f, "%.4f");
    ImGui::SliderFloat("speed", &speed, 0.0f, 3.0f, "%.3f");
    ImGui::SliderAngle("wind angle", &windAngle, 0.0f, 360.0f);
    ImGui::SliderFloat("steepness", &steepness, 0.0f, 1.0f, "%.4f");
    ImGui::SliderInt("numWaves", &numWaves, 0, maxWaves, "%d");
    ImGui::SliderFloat("freqRatio", &freqRatio, 1.0f, 2.0f, "%.4f");
    ImGui::SliderFloat("ampRatio", &ampRatio, 0.0f, 1.0f, "%.4f");
    ImGui::SliderFloat3("lightPos", glm::value_ptr(lightPos), 0, 300.0, "%.2f");
    ImGui::End();

    ImGui::Begin("lighting");
    ImGui::ColorEdit3("ambient", glm::value_ptr(lightAmbient),
                      ImGuiColorEditFlags_Float);
    ImGui::ColorEdit3("diffuse", glm::value_ptr(lightDiffuse),
                      ImGuiColorEditFlags_Float);
    ImGui::ColorEdit3("specular", glm::value_ptr(lightSpecular),
                      ImGuiColorEditFlags_Float);
    ImGui::End();

    view = camera.getViewMatrix();
    projection =
        glm::perspective((glm::radians(camera.zoom)),
                         (float)fbWidth / (float)fbHeight, 0.1f, 180.0f);
    glBindBuffer(GL_UNIFORM_BUFFER, uboMatrices);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(glm::mat4),
                    glm::value_ptr(projection));
    glBufferSubData(GL_UNIFORM_BUFFER, sizeof(glm::mat4), sizeof(glm::mat4),
                    glm::value_ptr(view));
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
    // glCheckError();

    // glBindVertexArray(gridVAO);
    // gridShader.use();
    // glm::mat4 gridModel = glm::mat4(1.0);
    // gridModel = glm::translate(gridModel, glm::vec3(0.0f, -3.0f, 0.0f));
    // gridModel = glm::scale(gridModel, glm::vec3(50.0f, 1.0f, 50.0f));
    // gridShader.setMat4("model", gridModel);
    // grid.Draw(gridShader);
    // glDrawArrays(GL_TRIANGLES, 0, 6);

    lightShader.use();

    glm::mat4 model(1.0f);
    model = glm::translate(model, lightPos);
    model = glm::scale(model, glm::vec3(0.2f));

    lightShader.setMat4("model", model);
    lightSphere.Draw(lightShader);

    float edgeLength = 2.0 * scale / (1024.0 - 1.0);
    oceanShader.use();
    glm::mat4 oceanModel = glm::mat4(1.0);
    oceanModel = glm::translate(oceanModel, glm::vec3(0.0, -10.0, 0.0));
    oceanModel = glm::scale(oceanModel, glm::vec3(scale));
    oceanShader.setMat4("model", oceanModel);
    oceanShader.setInt("irradianceMap", 0);
    oceanShader.setInt("prefilterMap", 1);
    oceanShader.setInt("brdfLUT", 2);
    oceanShader.setVec3("dirLight.direction", -lightPos);
    oceanShader.setVec3("dirLight.ambient", lightAmbient);
    oceanShader.setVec3("dirLight.diffuse", lightDiffuse);
    oceanShader.setVec3("dirLight.specular", lightSpecular);
    oceanShader.setFloat("uTime", (float)glfwGetTime());
    oceanShader.setFloat("steepness", steepness);
    oceanShader.setVec3("viewPos", camera.position);
    oceanShader.setFloat("edgeLength", edgeLength);
    oceanShader.setInt("numWaves", numWaves);
    oceanShader.setFloat("drag", 0.3f);
    oceanShader.setInt("maxWaves", maxWaves);
    oceanShader.setFloat("k", 2.0);
    oceanShader.setFloat("ao", 1.0f);
    oceanShader.setFloat("roughness", 0.28f);
    shader.setVec3("albedo", lightAmbient + lightDiffuse);
    shader.setFloat("ao", 1.0f);
    shader.setFloat("roughness", 0.28f);
    // glCheckError();

    float freq = 2.0 * M_PI / baseWavelength;
    float amp = baseAmplitude;

    for (int i = 0; i < numWaves; i++) {
      float angle = windAngle + waves[i].angleOffset;
      glm::vec2 dir(cos(angle), sin(angle));
      float phaseOffset = speed * sqrt(-GRAVITY.y * freq);
      std::string p = "geometricWaves[" + std::to_string(i) + "].";
      oceanShader.setFloat(p + "freq", freq);
      oceanShader.setFloat(p + "amp", amp);
      oceanShader.setFloat(p + "phaseOffset", phaseOffset);
      oceanShader.setVec2(p + "dir", dir);
      freq *= freqRatio;
      amp *= ampRatio;
    }

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, irradianceMap);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_CUBE_MAP, prefilterMap);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, brdfLUTTexture);
    ocean.Draw(oceanShader);

    shader.use();
    shader.setInt("irradianceMap", 0);
    shader.setInt("prefilterMap", 1);
    shader.setInt("brdfLUT", 2);
    shader.setVec3("viewPos", camera.position);
    shader.setVec3("albedo", 0.5f, 0.0f, 0.0f);
    shader.setFloat("ao", 1.0f);
    shader.setFloat("roughness", 0.28f);
    shader.setVec3("dirLight.direction", -lightPos);
    shader.setVec3("dirLight.ambient", 0.05f, 0.05f, 0.05f);
    shader.setVec3("dirLight.diffuse", 0.5f, 0.5f, 0.5f);
    shader.setVec3("dirLight.specular", 1.0f, 1.0f, 1.0f);

    // glm::mat4 bagModel(1.0f);
    // bagModel = glm::translate(bagModel, glm::vec3(20.0f, 0.0f, 4.0f));
    // shader.setMat4("model", bagModel);
    // shader.setVec3("material.diffuseColor", glm::vec3(0.8f, 0.5f, 0.2f));
    // bag.Draw(shader);

    // glActiveTexture(GL_TEXTURE0);
    // glBindTexture(GL_TEXTURE_CUBE_MAP, irradianceMap);
    // glActiveTexture(GL_TEXTURE1);
    // glBindTexture(GL_TEXTURE_CUBE_MAP, prefilterMap);
    // glActiveTexture(GL_TEXTURE2);
    // glBindTexture(GL_TEXTURE_2D, brdfLUTTexture);
    // renderScene(shader, fbWidth, fbHeight);

    glDepthMask(GL_FALSE);
    skyboxShader.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cubeMap);
    skybox.Draw(skyboxShader);
    glDepthMask(GL_TRUE);

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_DEPTH_TEST);
    glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    frameBufferShader.use();
    frameBufferShader.setInt("screenTexture", 0);

    glBindVertexArray(quadVAO);
    glBindTexture(GL_TEXTURE_2D, fbColorBuffer);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    glfwSwapBuffers(window);
    glfwSwapInterval(0);

    // TODO: Fix timestep | fix your timestep article
    // glfwWaitEventsTimeout(1.0 / 60.0);
    glfwPollEvents();
  }

  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();
  glfwTerminate();

  return 0;
}
