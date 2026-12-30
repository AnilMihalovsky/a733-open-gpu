/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
// xfb_ciz.c: ayni karede once normal cizim, sonra glDrawTransformFeedback (vkCmdDrawIndirectByteCountEXT). Surucu orada cizimi boler; onceki cizimler ve temizleme durmali.
// gcc -O2 xfb_ciz.c -o xfb_ciz -lEGL -lGL ; ./xfb_ciz
#define GL_GLEXT_PROTOTYPES
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <stdio.h>
#include <stdlib.h>
static GLuint sh(GLenum t, const char *k) { GLuint s = glCreateShader(t); GLint ok; char l[1024]; glShaderSource(s, 1, &k, 0); glCompileShader(s); glGetShaderiv(s, GL_COMPILE_STATUS, &ok); if (!ok) { glGetShaderInfoLog(s, 1024, 0, l); printf("SHADER %s\n", l); exit(2); } return s; }
int main(void)
{
	EGLDisplay d = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, 0); EGLConfig c; EGLint n; eglInitialize(d, 0, 0); eglBindAPI(EGL_OPENGL_API);
	eglChooseConfig(d, (EGLint[]){ EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE }, &c, 1, &n);
	EGLContext x = eglCreateContext(d, c, 0, (EGLint[]){ EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3, EGL_NONE }); if (!x) x = eglCreateContext(d, c, 0, (EGLint[]){ EGL_NONE }); if (!x || !eglMakeCurrent(d, 0, 0, x)) { printf("baglam yok %x\n", eglGetError()); return 2; }
	printf("%s | %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));
	enum { W = 256, H = 128 }; GLuint P = glCreateProgram(), va, vb[2], xf, t, f, z;
	glAttachShader(P, sh(GL_VERTEX_SHADER, "#version 140\n#extension GL_ARB_explicit_attrib_location : require\nlayout(location = 0) in vec4 p; out vec4 q; uniform vec4 k; void main() { gl_Position = q = p + vec4(k.xy, 0, 0); }")); glAttachShader(P, sh(GL_FRAGMENT_SHADER, "#version 140\nuniform vec4 r; out vec4 o; void main() { o = r; }"));
	glTransformFeedbackVaryings(P, 1, (const char *[]){ "q" }, GL_INTERLEAVED_ATTRIBS); glLinkProgram(P); glUseProgram(P); GLint k = glGetUniformLocation(P, "k"), r = glGetUniformLocation(P, "r");
	float v[6][4] = { { -1, -1, 0, 1 }, { -.5f, -1, 0, 1 }, { -1, 1, 0, 1 }, { -1, 1, 0, 1 }, { -.5f, -1, 0, 1 }, { -.5f, 1, 0, 1 } };
	glGenVertexArrays(1, &va); glBindVertexArray(va); glGenBuffers(2, vb); glBindBuffer(GL_ARRAY_BUFFER, vb[1]); glBufferData(GL_ARRAY_BUFFER, sizeof v, 0, GL_DYNAMIC_COPY); glBindBuffer(GL_ARRAY_BUFFER, vb[0]); glBufferData(GL_ARRAY_BUFFER, sizeof v, v, GL_STATIC_DRAW); glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, 0, 0, 0);
	glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, W, H); glGenRenderbuffers(1, &z); glBindRenderbuffer(GL_RENDERBUFFER, z); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, W, H); glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, z); glViewport(0, 0, W, H);
	glGenTransformFeedbacks(1, &xf); glBindTransformFeedback(GL_TRANSFORM_FEEDBACK, xf); glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, vb[1]);
	glEnable(GL_RASTERIZER_DISCARD); glUniform4f(k, .5f, 0, 0, 0); glBeginTransformFeedback(GL_TRIANGLES); glDrawArrays(GL_TRIANGLES, 0, 6); glEndTransformFeedback(); glDisable(GL_RASTERIZER_DISCARD); glFinish();
	int kotu = 0; for (int kip = 0; kip < 3; kip++) { // 0: cizim + xfb cizimi, 1: ardindan bir cizim daha, 2: ayni karede yakala + ciz
		glClearColor(0, 0, 1, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
		glUniform4f(k, 0, 0, 0, 0); glUniform4f(r, 1, 0, 0, 1); glDrawArrays(GL_TRIANGLES, 0, 6);
		if (kip == 2) { glUniform4f(k, .5f, 0, 0, 0); glUniform4f(r, 1, 1, 1, 1); glBeginTransformFeedback(GL_TRIANGLES); glDrawArrays(GL_TRIANGLES, 0, 6); glEndTransformFeedback(); }
		glBindBuffer(GL_ARRAY_BUFFER, vb[1]); glVertexAttribPointer(0, 4, GL_FLOAT, 0, 0, 0); glUniform4f(k, 0, 0, 0, 0); glUniform4f(r, 0, 1, 0, 1); glDrawTransformFeedback(GL_TRIANGLES, xf); glBindBuffer(GL_ARRAY_BUFFER, vb[0]); glVertexAttribPointer(0, 4, GL_FLOAT, 0, 0, 0);
		if (kip) { glUniform4f(k, 1, 0, 0, 0); glUniform4f(r, 1, 1, 0, 1); glDrawArrays(GL_TRIANGLES, 0, 6); }
		static unsigned p[H][W]; glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, p); unsigned b[4] = { 0xff0000ff, 0xff00ff00, kip ? 0xff00ffff : 0xffff0000, 0xffff0000 }; int y = 0; for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) y += p[j][i] != b[i / 64];
		printf("kip %d: %d piksel yanlis (%08x %08x %08x %08x) gl %x\n", kip, y, p[60][20], p[60][90], p[60][150], p[60][220], glGetError()); kotu += y; }
	printf("SONUC xfb: YANLIS %d\n", kotu); return kotu != 0;
}
