vec4 effect(vec4 color, vec2 uv) {
  return vec4(vec3(dot(color.rgb, vec3(0.2126, 0.7152, 0.0722))), color.a);
}
