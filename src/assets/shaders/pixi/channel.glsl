precision mediump float;

varying vec2 vTextureCoord;
uniform sampler2D uSampler;
uniform float strength;

void main(void) {
  vec4 c = texture2D(uSampler, vTextureCoord);
  gl_FragColor = mix(c, vec4(c.bgr, c.a), strength);
}
