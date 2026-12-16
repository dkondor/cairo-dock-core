attribute vec2 position;

uniform mat3 tr; // transform matrix: combination of scaling to the correct size, 2D rotations and translations

varying vec2 texc;

void main() {
	vec3 x1 = tr * vec3(position, 1.0); // transformed xy points in viewport coordinate space + untransformed w (that we don't care about)
	gl_Position = vec4(x1.xy, 0.0, 1.0);
	texc = (vec2(position.x, -1.0 * position.y) + 1.0) * 0.5;
}

