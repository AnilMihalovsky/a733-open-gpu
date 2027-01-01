#version 450
layout(set=0,binding=0) uniform sampler2D t; layout(location=0) out vec4 c; void main(){ c=texelFetch(t,min(ivec2(gl_FragCoord.xy),textureSize(t,0)-1),0); }
