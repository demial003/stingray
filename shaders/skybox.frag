#version 430 core
out vec4 FragColor;

in vec3 TexCoords;

// uniform samplerCube skybox;
uniform samplerCube prefilterMap;

void main()
{    
	 FragColor = textureLod(prefilterMap, TexCoords, 1.2);
  //     FragColor = texture(skybox, TexCoords);
}
