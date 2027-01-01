#version 450
layout(set=0,binding=0) uniform sampler2D t; layout(location=0) out vec4 c; void main(){ c=textureLod(t,gl_FragCoord.xy/64.0,0.0); }
