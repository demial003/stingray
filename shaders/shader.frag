#version 430 core
out vec4 FragColor;

    const float PI = 3.14159265359;
  
struct Material {
  sampler2D texture_diffuse1;
  sampler2D texture_specular1;
  vec3 diffuseColor;
  float shininess;
};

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

uniform DirLight dirLight;
uniform Material material;
uniform vec3 viewPos;

uniform vec3 albedo;
uniform float metallic;
uniform float roughness;
uniform float ao;

vec3 CalcDirLight(DirLight light, vec3 normal, vec3 viewDir) {
  vec3 lightDir = normalize(-light.direction);

  float diff = max(dot(normal, lightDir), 0.0);

  vec3 halfDir = normalize(lightDir + viewDir);
  vec3 reflectDir = reflect(-lightDir, normal);
  float spec = pow(max(dot(normal, halfDir), 0.0), material.shininess);

  vec3 ambient = light.ambient * vec3(1.0, 1.0, 1.0);
  vec3 diffuse = light.diffuse * diff *
                 vec3(texture(material.texture_diffuse1, TexCoords)) *
                 material.diffuseColor;
  vec3 specular = light.specular * spec * 
                  vec3(texture(material.texture_specular1, TexCoords));

  return (ambient + diffuse + specular);
}

vec3 schlickFresnel(float cosTheta, vec3 F0){
	return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 schlickFresnelRoughness(float cosTheta, vec3 F0, float roughness)
{
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

float DistributionGGX(vec3 N, vec3 H, float roughness)
{
    float a      = roughness*roughness;
    float a2     = a*a;
    float NdotH  = max(dot(N, H), 0.0);
    float NdotH2 = NdotH*NdotH;
	
    float num   = a2;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    denom = PI * denom * denom;
	
    return num / denom;
}

float GeometrySchlickGGX(float NdotV, float roughness)
{
    float r = (roughness + 1.0);
    float k = (r*r) / 8.0;

    float num   = NdotV;
    float denom = NdotV * (1.0 - k) + k;
	
    return num / denom;
}

float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness)
{
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    float ggx2  = GeometrySchlickGGX(NdotV, roughness);
    float ggx1  = GeometrySchlickGGX(NdotL, roughness);
	
    return ggx1 * ggx2;
}

vec3 calcDirLightPBR(vec3 normal, DirLight light,vec3 viewDir){
  float distance = length(viewPos - FragPos);
  vec3 radiance = light.diffuse;

  vec3 lightDir = normalize(-light.direction);
  vec3 F0 = vec3(0.04);
  F0 = mix(F0, albedo, metallic);

  vec3 halfDir = normalize(lightDir + viewDir);
  float NdotV = max(dot(normal, viewDir), 0.0);
  float NdotL = max(dot(normal, lightDir), 0.0);
  

  float NDF = DistributionGGX(normal, halfDir, roughness);       
  float G   = GeometrySmith(normal, viewDir, lightDir, roughness);
  vec3 diffuseFresnel = schlickFresnelRoughness(NdotV, F0, roughness);
  vec3 ambientFresnel = schlickFresnelRoughness(NdotV, F0, roughness);

  vec3 numerator    = NDF * G * ambientFresnel;
  float denominator = 4.0 * max(dot(normal, viewDir), 0.0) * max(dot(normal, lightDir), 0.0)  + 0.0001;

  vec3 specular  = numerator / denominator;
  vec3 kSdiffuse = diffuseFresnel;
  vec3 kDdiffuse = vec3(1.0) - kSdiffuse * 1.0 - metallic;

  vec3 kSambient = ambientFresnel;
  vec3 kDambient = vec3(1.0) - kSambient * 1.0 - metallic;
  vec3 irradiance = texture(irradianceMap, normal).rgb;
  vec3 diffuse = irradiance * albedo;
  vec3 ambient = (kDambient * diffuse) * ao;

  vec3 Lo = (kDambient * albedo / PI + specular) * radiance * NdotL;

  vec3 result   = ambient + Lo;
  result = result / (result + vec3(1.0));
  return result;
}

void main() {
  vec3 normal = normalize(Normal);
  vec3 viewDir = normalize(viewPos - FragPos);

  // vec3 result = CalcDirLight(dirLight, norm, viewDir); 
  vec3 result = calcDirLightPBR(normal, dirLight, viewDir);
  FragColor = vec4(result, 1.0);

}
