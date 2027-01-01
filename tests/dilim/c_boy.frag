#version 450
layout(set=0,binding=0) uniform sampler2D t; layout(location=0) out vec4 c; void main(){ c=texture(t,gl_FragCoord.xy/vec2(textureSize(t,0))); }
