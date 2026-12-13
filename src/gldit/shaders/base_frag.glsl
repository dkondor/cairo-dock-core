precision highp float;

uniform sampler2D tex;
uniform float aa;
varying vec2 texc;

void main() {
  gl_FragColor = aa * texture2D(tex, texc);
}

