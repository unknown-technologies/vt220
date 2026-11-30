#version 330

layout(location = 0) in vec3 position;

uniform int rotation;

out vec2 pos;

void main(void)
{
	gl_Position = vec4(position.xyz, 1.0);

	vec2 screen = (position.xy + vec2(1.0, 1.0)) / 2.0;

	switch(rotation) {
		default:
		case 0:
			pos = vec2(screen.x, 1.0 - screen.y);
			break;
		case 90:
			pos = vec2(1.0 - screen.y, 1.0 - screen.x);
			break;
		case 180:
			pos = vec2(1.0 - screen.x, screen.y);
			break;
		case 270:
			pos = vec2(screen.y, screen.x);
			break;
	}
}
