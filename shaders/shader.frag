#version 430 core
out vec4 FragColor;

const float PI = 3.14159265359;

struct DirLight {
  vec3 direction;
  vec3 ambient;
  vec3 diffuse;
  vec3 specular;
};

in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoords;

uniform samplerCube irradianceMap;
uniform samplerCube prefilterMap;
uniform sampler2D brdfLUT;

uniform DirLight dirLight;
uniform vec3 viewPos;

uniform vec3 albedo;
uniform float metallic;
uniform float roughness;
uniform float ao;

vec3 schlickFresnel(float cosTheta, vec3 F0) {
  return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 schlickFresnelRoughness(float cosTheta, vec3 F0, float roughness) {
  return F0 + (max(vec3(1.0 - roughness), F0) - F0) *
                  pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

float DistributionGGX(vec3 N, vec3 H, float roughness) {
  float a = roughness * roughness;
  float a2 = a * a;
  float NdotH = max(dot(N, H), 0.0);
  float NdotH2 = NdotH * NdotH;

  float denom = NdotH2 * (a2 - 1.0) + 1.0;
  return a2 / (PI * denom * denom);
}

// direct-lighting form of k
float GeometrySchlickGGX(float NdotV, float roughness) {
  float r = roughness + 1.0;
  float k = (r * r) / 8.0;
  return NdotV / (NdotV * (1.0 - k) + k);
}

float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
  float NdotV = max(dot(N, V), 0.0);
  float NdotL = max(dot(N, L), 0.0);
  return GeometrySchlickGGX(NdotV, roughness) *
         GeometrySchlickGGX(NdotL, roughness);
}

vec3 calcDirLightPBR(vec3 normal, DirLight light, vec3 viewDir) {
  vec3 lightDir = normalize(-light.direction);
  vec3 halfDir = normalize(lightDir + viewDir);

  float NdotV = max(dot(normal, viewDir), 0.0);
  float NdotL = max(dot(normal, lightDir), 0.0);
  float HdotV = max(dot(halfDir, viewDir), 0.0);

  vec3 F0 = mix(vec3(0.04), albedo, metallic);

  // direct light
  vec3 radiance = light.diffuse;

  float NDF = DistributionGGX(normal, halfDir, roughness);
  float G = GeometrySmith(normal, viewDir, lightDir, roughness);
  vec3 F_direct = schlickFresnel(HdotV, F0);

  vec3 spec = (NDF * G * F_direct) / (4.0 * NdotV * NdotL + 0.0001);
  vec3 kD_direct = (vec3(1.0) - F_direct) * (1.0 - metallic);

  vec3 Lo = (kD_direct * albedo / PI + spec) * radiance * NdotL;

  // image-based lighting
  vec3 R = reflect(-viewDir, normal);
  vec3 F = schlickFresnelRoughness(NdotV, F0, roughness);

  vec3 kS = F;
  vec3 kD = (1.0 - kS) * (1.0 - metallic);

  vec3 irradiance = texture(irradianceMap, normal).rgb;
  vec3 diffuse = irradiance * albedo;

  const float MAX_REFLECTION_LOD = 4.0;
  vec3 prefilteredColor =
      textureLod(prefilterMap, R, roughness * MAX_REFLECTION_LOD).rgb;
  vec2 envBRDF = texture(brdfLUT, vec2(NdotV, roughness)).rg;
  vec3 specular = prefilteredColor * (F * envBRDF.x + envBRDF.y);

  vec3 ambient = (kD * diffuse + specular) * ao;

  vec3 result = ambient + Lo;
  return result / (result + vec3(1.0)); // Reinhard
}

void main() {
  vec3 normal = normalize(Normal);
  vec3 viewDir = normalize(viewPos - FragPos);

  FragColor = vec4(calcDirLightPBR(normal, dirLight, viewDir), 1.0);
}
