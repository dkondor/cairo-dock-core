attribute vec3 position;

uniform float t; // current progression
uniform mat2 tr; // transform matrix to take into account the dock's orientation

varying vec2 texc;

void main() {
	vec2 texc1 = position.xy;
	vec2 pos1 = vec2 (position.x * (1.0 - t), position.y);
	
	gl_Position = vec4(tr * pos1, 1.0 * t * position.z, 1.0 + 0.5 * t * position.z);
	texc = 0.5 * (tr * texc1 + vec2(1.0, 1.0));
}

