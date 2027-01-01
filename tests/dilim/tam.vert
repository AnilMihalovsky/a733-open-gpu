#version 450
layout(location=0) out vec2 u; void main(){ vec2 p=vec2(gl_VertexIndex==1?2.:0.,gl_VertexIndex==2?2.:0.); u=p; gl_Position=vec4(p*2.-1.,0,1); }
