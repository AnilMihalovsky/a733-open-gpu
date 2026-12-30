/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
// goruntu.c: iki Mesa yiginini TAM KARE karsilastirmak icin. Her sahneyi 320x240 FBO'ya cizer,
// tum kareyi okur, FNV-1a ozetini yazar; GORUNTU_DIR verilirse sahne.ppm dosyalarini da kaydeder.
// gcc -O2 goruntu.c -o goruntu -lEGL -lGLESv2 -lm
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 320
#define H 240

static GLuint derle(GLenum tur, const char *k)
{
	GLuint s = glCreateShader(tur); GLint ok; char log[2048];
	glShaderSource(s, 1, &k, NULL); glCompileShader(s);
	glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (!ok) { glGetShaderInfoLog(s, sizeof log, NULL, log); printf("SHADER HATA: %s\n", log); exit(1); }
	return s;
}
static GLuint program(const char *vs, const char *fs)
{
	GLuint p = glCreateProgram();
	glAttachShader(p, derle(GL_VERTEX_SHADER, vs)); glAttachShader(p, derle(GL_FRAGMENT_SHADER, fs));
	glBindAttribLocation(p, 0, "p"); glLinkProgram(p);
	GLint ok; glGetProgramiv(p, GL_LINK_STATUS, &ok); if (!ok) { printf("LINK HATA\n"); exit(1); }
	return p;
}

static const char *VS =
	"attribute vec2 p; uniform vec4 xf; varying vec2 uv; varying vec4 vc;"
	"void main(){ vec2 q = p * xf.xy + xf.zw; uv = p*0.5+0.5; vc = vec4(uv, 1.0-uv.x, 0.6);"
	" gl_Position = vec4(q, 0.0, 1.0); }";

static const char *FS[] = {
	/* 0 sabit renk */
	"precision mediump float; void main(){ gl_FragColor = vec4(0.02,0.03,0.04,0.05); }",
	/* 1 varying */
	"precision mediump float; varying vec4 vc; void main(){ gl_FragColor = vc; }",
	/* 2 doku */
	"precision mediump float; varying vec2 uv; uniform sampler2D t; void main(){ gl_FragColor = texture2D(t, uv*2.0); }",
	/* 3 doku * varying */
	"precision mediump float; varying vec2 uv; varying vec4 vc; uniform sampler2D t; void main(){ gl_FragColor = texture2D(t, uv*1.3+0.1) * vc; }",
	/* 4 matematik */
	"precision highp float; varying vec2 uv; void main(){ float a = sin(uv.x*17.0)*cos(uv.y*13.0);"
	" float b = pow(abs(a)+0.01, 0.7); vec3 c = vec3(b, fract(a*3.7), sqrt(uv.x*uv.y));"
	" for (int i = 0; i < 8; i++) c = abs(c*1.3 - 0.4); gl_FragColor = vec4(clamp(c,0.0,1.0), 0.7); }",
	/* 5 discard */
	"precision mediump float; varying vec2 uv; void main(){ if (fract(uv.x*9.0) < 0.3) discard;"
	" gl_FragColor = vec4(uv, 0.3, 0.5); }",
	/* 6 kosullu + mix */
	"precision mediump float; varying vec2 uv; uniform sampler2D t; void main(){ vec4 a = texture2D(t, uv);"
	" vec4 b = vec4(uv.yx, 0.5, 0.25); gl_FragColor = (uv.x > uv.y) ? mix(a, b, 0.3) : a*b + 0.1; }",
};
#define NFS (sizeof FS / sizeof FS[0])

struct blend { const char *ad; int on; GLenum s, d, eq; };
static const struct blend BL[] = {
	{ "opak", 0, 0, 0, 0 },
	{ "add", 1, GL_ONE, GL_ONE, GL_FUNC_ADD },
	{ "alfa", 1, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_FUNC_ADD },
	{ "carp", 1, GL_DST_COLOR, GL_ZERO, GL_FUNC_ADD },
	{ "cikar", 1, GL_ONE, GL_ONE, GL_FUNC_REVERSE_SUBTRACT },
	{ "premul", 1, GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_FUNC_ADD },
};
#define NBL (sizeof BL / sizeof BL[0])

static int egl_kur(void)
{
	PFNEGLGETPLATFORMDISPLAYEXTPROC gpd = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
	EGLDisplay d = gpd(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
	EGLint maj, min;
	if (d == EGL_NO_DISPLAY || !eglInitialize(d, &maj, &min)) { printf("EGL yok\n"); return 1; }
	EGLint ca[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE };
	EGLConfig c; EGLint n; eglChooseConfig(d, ca, &c, 1, &n);
	eglBindAPI(EGL_OPENGL_ES_API);
	EGLint xa[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
	EGLContext x = eglCreateContext(d, n ? c : EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, xa);
	if (x == EGL_NO_CONTEXT || !eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, x)) { printf("EGL context yok\n"); return 1; }
	return 0;
}

int main(void)
{
	if (egl_kur()) return 1;
	const char *dir = getenv("GORUNTU_DIR");
	GLuint fbo, rt; glGenFramebuffers(1, &fbo); glGenTextures(1, &rt);
	glBindTexture(GL_TEXTURE_2D, rt); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rt, 0);
	glViewport(0, 0, W, H);

	unsigned char *img = malloc(128 * 128 * 4);
	for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) { unsigned char *q = img + 4 * (y * 128 + x);
		q[0] = x * 2; q[1] = (x ^ y) * 2; q[2] = y * 2; q[3] = (x + y); }
	GLuint tex; glGenTextures(1, &tex); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 128, 128, 0, GL_RGBA, GL_UNSIGNED_BYTE, img); free(img);
	glGenerateMipmap(GL_TEXTURE_2D);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

	float qv[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
	GLuint quad; glGenBuffers(1, &quad); glBindBuffer(GL_ARRAY_BUFFER, quad);
	glBufferData(GL_ARRAY_BUFFER, sizeof qv, qv, GL_STATIC_DRAW);
	glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);

	GLuint pr[NFS]; for (unsigned i = 0; i < NFS; i++) pr[i] = program(VS, FS[i]);
	unsigned char *px = malloc(W * H * 4);
	unsigned long long toplam = 1469598103934665603ULL;
	for (unsigned f = 0; f < NFS; f++) for (unsigned b = 0; b < NBL; b++) {
		glClearColor(0.25f, 0.5f, 0.75f, 0.5f); glClear(GL_COLOR_BUFFER_BIT);
		glUseProgram(pr[f]);
		GLint lx = glGetUniformLocation(pr[f], "xf");
		if (BL[b].on) { glEnable(GL_BLEND); glBlendFunc(BL[b].s, BL[b].d); glBlendEquation(BL[b].eq); }
		else glDisable(GL_BLEND);
		/* ust uste binen 5 kaydirilmis quad: siralama ve blend birikimi test edilsin */
		for (int k = 0; k < 5; k++) {
			glUniform4f(lx, 0.8f - 0.1f * k, 0.7f, -0.15f + 0.07f * k, 0.1f - 0.05f * k);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		}
		glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px);
		unsigned long long h = 1469598103934665603ULL;
		for (int i = 0; i < W * H * 4; i++) { h ^= px[i]; h *= 1099511628211ULL; }
		toplam ^= h; toplam *= 1099511628211ULL;
		printf("fs%u_%-7s %016llx  merkez %3d %3d %3d %3d\n", f, BL[b].ad, h,
		       px[(H / 2 * W + W / 2) * 4], px[(H / 2 * W + W / 2) * 4 + 1], px[(H / 2 * W + W / 2) * 4 + 2], px[(H / 2 * W + W / 2) * 4 + 3]);
		if (dir) {
			char yol[512]; snprintf(yol, sizeof yol, "%s/fs%u_%s.ppm", dir, f, BL[b].ad);
			FILE *o = fopen(yol, "wb");
			if (o) { fprintf(o, "P6\n%d %d\n255\n", W, H);
				for (int y = H - 1; y >= 0; y--) for (int x = 0; x < W; x++) fwrite(px + (y * W + x) * 4, 1, 3, o);
				fclose(o); }
		}
	}
	printf("TOPLAM %016llx glGetError 0x%x\n", toplam, glGetError());
	return 0;
}
