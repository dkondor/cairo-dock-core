attribute vec4 position;

uniform vec4 square;
uniform vec2 vp;
varying vec2 texc;

void main() {
  vec2 c1 = (2.0 * square.xy + square.zw) / vp - 1.0;
  gl_Position = vec4(c1, 0.0, 0.0) + position * vec4(square.zw / vp, 0.0, 1.0);
  texc = (vec2(position.x, -1.0 * position.y) + 1.0) * 0.5;
}

