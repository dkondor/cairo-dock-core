attribute vec2 position;

uniform float t; // current progression
uniform mat2 tr; // transform matrix to take into account the dock's orientation

varying vec2 texc;

void main() {
	vec2 texc1;
	vec2 pos1;
	if (position.y < 0.0)
	{
		// bottom part
		texc1 = vec2(position.x, 2.0 * t - 1.0);
		pos1 = vec2(position.x * pow (1.0 - t, 5.0), -1.0);
	}
	else
	{
		// top part
		texc1 = vec2(position.x, 1.0);
		pos1 = vec2(position.x * (0.2 + 0.8 * pow (1.0 - t, 1.5)), 1.0 - 2.0 * t);
	}
	
	gl_Position = vec4(tr * pos1, 0.0, 1.0);
	texc = 0.5 * (tr * texc1 + vec2(1.0, 1.0));
}

