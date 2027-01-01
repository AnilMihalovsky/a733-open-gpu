#version 450
layout(set=0,binding=0) uniform sampler2D t; layout(location=0) out vec4 c; void main(){ c=textureGrad(t,gl_FragCoord.xy/64.0,vec2(1./64,0),vec2(0,1./64)); }
