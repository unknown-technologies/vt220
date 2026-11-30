#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <assert.h>
#include <GL/gl.h>
#ifdef _WIN32
#include <GL/glext.h>
#endif
#include <math.h>

#include "types.h"
#include "vt.h"
#include "vtfont.h"
#include "renderer.h"
#include "error.h"

#define	SCREEN_WIDTH_80		800
#define	SCREEN_WIDTH_132	(132 * 9)
#define	SCREEN_HEIGHT		240

#define	BLUR_WIDTH_80		SCREEN_WIDTH_80
#define	BLUR_WIDTH_132		SCREEN_WIDTH_132
#define	BLUR_HEIGHT		(SCREEN_HEIGHT * 2)

#define	FONT_WIDTH		10
#define	FONT_HEIGHT		288

#define	DRCS_WIDTH		10
#define	DRCS_HEIGHT		94

#define	TEXT_WIDTH		80
#define	TEXT_HEIGHT		24
#define	SETUP_TEXT_HEIGHT	8

#define	CURSOR_OFF_TIME		(2.0f / 3.0f)
#define	CURSOR_ON_TIME		(4.0f / 3.0f)
#define	CURSOR_TIME		(CURSOR_OFF_TIME + CURSOR_ON_TIME)

#define	BLINK_OFF_TIME		1.8f
#define	BLINK_ON_TIME		1.8f
#define	BLINK_TIME		(BLINK_OFF_TIME + BLINK_ON_TIME)

extern const char vt220_vert[];
extern const char vt220_frag[];

extern const char post_vert[];
extern const char post_frag[];

extern const char blur_vert[];
extern const char blur_frag[];

#ifdef _WIN32
/* these functions are defined in main.c */
extern PFNGLGENFRAMEBUFFERSPROC		glGenFramebuffers;
extern PFNGLBINDFRAMEBUFFERPROC		glBindFramebuffer;
extern PFNGLFRAMEBUFFERTEXTURE2DPROC	glFramebufferTexture2D;
extern PFNGLCHECKFRAMEBUFFERSTATUSPROC	glCheckFramebufferStatus;
extern PFNGLGETSTRINGIPROC		glGetStringi;
extern PFNGLGETUNIFORMLOCATIONPROC	glGetUniformLocation;
extern PFNGLUSEPROGRAMPROC		glUseProgram;
extern PFNGLACTIVETEXTUREPROC		glActiveTexture;
extern PFNGLUNIFORM1IPROC		glUniform1i;
extern PFNGLUNIFORM1UIPROC		glUniform1ui;
extern PFNGLUNIFORM2UIPROC		glUniform2ui;
extern PFNGLUNIFORM1FPROC		glUniform1f;
extern PFNGLUNIFORM2FPROC		glUniform2f;
extern PFNGLUNIFORM3FVPROC		glUniform3fv;
extern PFNGLGENBUFFERSPROC		glGenBuffers;
extern PFNGLBINDBUFFERPROC		glBindBuffer;
extern PFNGLBUFFERDATAPROC		glBufferData;
extern PFNGLGENVERTEXARRAYSPROC		glGenVertexArrays;
extern PFNGLBINDVERTEXARRAYPROC		glBindVertexArray;
extern PFNGLENABLEVERTEXATTRIBARRAYPROC	glEnableVertexAttribArray;
extern PFNGLVERTEXATTRIBPOINTERPROC	glVertexAttribPointer;
extern PFNGLCREATESHADERPROC		glCreateShader;
extern PFNGLSHADERSOURCEPROC		glShaderSource;
extern PFNGLCOMPILESHADERPROC		glCompileShader;
extern PFNGLGETSHADERIVPROC		glGetShaderiv;
extern PFNGLGETSHADERINFOLOGPROC	glGetShaderInfoLog;
extern PFNGLDELETESHADERPROC		glDeleteShaderProc;
extern PFNGLCREATEPROGRAMPROC		glCreateProgram;
extern PFNGLATTACHSHADERPROC		glAttachShader;
extern PFNGLLINKPROGRAMPROC		glLinkProgram;
extern PFNGLGETPROGRAMIVPROC		glGetProgramiv;
extern PFNGLGETPROGRAMINFOLOGPROC	glGetProgramInfoLog;
extern PFNGLDETACHSHADERPROC		glDetachShader;
extern PFNGLDELETESHADERPROC		glDeleteShader;
extern PFNGLDELETEPROGRAMPROC		glDeleteProgram;
#endif

static const float quad_vertices[] = {
	-1.0f, -1.0f,  0.0f,
	 1.0f, -1.0f,  0.0f,
	 1.0f,  1.0f,  0.0f,

	 1.0f,  1.0f,  0.0f,
	-1.0f,  1.0f,  0.0f,
	-1.0f, -1.0f,  0.0f
};

#define	QUAD_VTX_CNT	(sizeof(quad_vertices) / (sizeof(*quad_vertices) * 3))

static const GLfloat vt220_colors[3][3] = {
	/* phosphor color: green */
	{ 0.10f, 0.90f, 0.10f },

	/* phosphor color: white */
	{ 0.90f, 0.90f, 0.90f },

	/* phosphor color: amber */
	{ 1.00f, 0.658824f, 0.00f }
};

void VTInitRenderer(VTRenderer* self, VT220* vt)
{
	memset(self, 0, sizeof(VTRenderer));
	self->vt = vt;

	self->blink_time = 0;
	self->enable_glow = true;
	self->was_132col = false;
	self->focus = 0.75f;
	self->intensity = 1.0f;
	self->raw = false;
	self->simple_phosphor = false;
	self->rotation = 0;

	self->vt_shader = VTCreateShader(vt220_vert, vt220_frag);
	self->vt_shader_font = glGetUniformLocation(self->vt_shader, "font");
	self->vt_shader_drcs = glGetUniformLocation(self->vt_shader, "drcs");
	self->vt_shader_text = glGetUniformLocation(self->vt_shader, "text");
	self->vt_shader_line_attributes = glGetUniformLocation(self->vt_shader, "line_attributes");
	self->vt_shader_setup_text = glGetUniformLocation(self->vt_shader, "setup_text");
	self->vt_shader_setup_line_attributes = glGetUniformLocation(self->vt_shader, "setup_line_attributes");
	self->vt_shader_text_size = glGetUniformLocation(self->vt_shader, "text_size");
	self->vt_shader_cursor = glGetUniformLocation(self->vt_shader, "cursor");
	self->vt_shader_cursor_time = glGetUniformLocation(self->vt_shader, "cursor_time");
	self->vt_shader_blink_time = glGetUniformLocation(self->vt_shader, "blink_time");
	self->vt_shader_mode = glGetUniformLocation(self->vt_shader, "mode");
	self->vt_shader_in_setup = glGetUniformLocation(self->vt_shader, "in_setup");
	self->vt_shader_block_cursor = glGetUniformLocation(self->vt_shader, "block_cursor");
	self->vt_shader_intensity = glGetUniformLocation(self->vt_shader, "intensity");
	self->vt_shader_scrolling = glGetUniformLocation(self->vt_shader, "scrolling");
	self->vt_shader_scroll_text = glGetUniformLocation(self->vt_shader, "scroll_text");
	self->vt_shader_scroll_attributes = glGetUniformLocation(self->vt_shader, "scroll_attributes");
	self->vt_shader_scroll_time = glGetUniformLocation(self->vt_shader, "scroll_time");
	self->vt_shader_margin_top = glGetUniformLocation(self->vt_shader, "margin_top");
	self->vt_shader_margin_bottom = glGetUniformLocation(self->vt_shader, "margin_bottom");

	self->blur_shader = VTCreateShader(blur_vert, blur_frag);
	self->blur_shader_tex = glGetUniformLocation(self->blur_shader, "image");
	self->blur_shader_dir = glGetUniformLocation(self->blur_shader, "direction");

	self->post_shader = VTCreateShader(post_vert, post_frag);
	self->post_shader_fbtex = glGetUniformLocation(self->post_shader, "vt220_screen");
	self->post_shader_blurtex = glGetUniformLocation(self->post_shader, "blur_texture");
	self->post_shader_enableglow = glGetUniformLocation(self->post_shader, "enable_glow");
	self->post_shader_is132col = glGetUniformLocation(self->post_shader, "is_132col");
	self->post_shader_raw = glGetUniformLocation(self->post_shader, "raw_mode");
	self->post_shader_simple = glGetUniformLocation(self->post_shader, "use_simple_phosphor");
	self->post_shader_focus = glGetUniformLocation(self->post_shader, "focus");
	self->post_shader_rotation = glGetUniformLocation(self->post_shader, "rotation");
	self->post_shader_colorscheme = glGetUniformLocation(self->post_shader, "colorscheme");
	GL_ERROR();

	VTCreateBuffers(self);
	VTCreateFrameBuffer(self);
	VTCreateFontTexture(self);
	VTCreateDRCSTexture(self);
	VTCreateTextTexture(self);

	VTCreateBlurFrameBuffer(self);
}

void VTEnableGlow(VTRenderer* self, bool enabled)
{
	self->enable_glow = enabled;
}

void VTSetRaw(VTRenderer* self, bool raw)
{
	self->raw = raw;
}

void VTSetSimplePhosphor(VTRenderer* self, bool simple)
{
	self->simple_phosphor = simple;
}

void VTSetFocus(VTRenderer* self, float focus)
{
	self->focus = focus;
}

void VTSetIntensity(VTRenderer* self, float intensity)
{
	self->intensity = intensity;
}

void VTSetRotation(VTRenderer* self, int rotation)
{
	self->rotation = rotation;
}

void VTSetAltScreen(VTRenderer* self, VTScreen* altscreen)
{
	self->altscreen = altscreen;
}

void VTProcess(VTRenderer* self, unsigned long dt)
{
	self->blink_time = (self->blink_time + dt)
		% (unsigned long) roundf(BLINK_TIME * 1000.0f);
}

void VTRender(VTRenderer* self, unsigned int width, unsigned int height)
{
	GL_ERROR();

	// PASS 0: render VT220 screen to texture
	VTRenderTerminal(self);

	GL_ERROR();

	// PASS 1/2/3/4: blur
	VTRenderBlur(self);

	GL_ERROR();

	// PASS 5: post-process VT220 screen
	glViewport(0, 0, width, height);
	glUseProgram(self->post_shader);

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, self->vt_tex);
	glUniform1i(self->post_shader_fbtex, 0);

	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, self->blur_tex[1]);
	glUniform1i(self->post_shader_blurtex, 1);

	glUniform1i(self->post_shader_enableglow, self->enable_glow);
	glUniform1i(self->post_shader_is132col, (self->vt->mode & DECCOLM) != 0);
	glUniform1i(self->post_shader_raw, self->raw);
	glUniform1i(self->post_shader_simple, self->simple_phosphor);
	glUniform1f(self->post_shader_focus, self->focus);
	glUniform1i(self->post_shader_rotation, self->rotation);
	glUniform3fv(self->post_shader_colorscheme, 1, (GLfloat*) vt220_colors[self->vt->screen_color]);

	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	glBindVertexArray(self->quad_vao);
	glDrawArrays(GL_TRIANGLES, 0, QUAD_VTX_CNT);

	GL_ERROR();

	self->was_132col = self->vt->mode & DECCOLM;
}

void VTRenderTerminal(VTRenderer* self)
{
	unsigned int width = self->vt->mode & DECCOLM ? SCREEN_WIDTH_132 : SCREEN_WIDTH_80;
	bool resize = !!(self->vt->mode & DECCOLM) != self->was_132col;
	bool altscreen = self->altscreen && !(self->vt->mode & DECINIT);

	if(resize) {
		glBindTexture(GL_TEXTURE_2D, self->vt_tex);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, SCREEN_HEIGHT, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	}
	GL_ERROR();

	// PASS 0: render VT220 screen to texture
	glBindFramebuffer(GL_FRAMEBUFFER, self->vt_fb);
	glClear(GL_COLOR_BUFFER_BIT);
	glViewport(0, 0, width, SCREEN_HEIGHT);
	GL_ERROR();

	glUseProgram(self->vt_shader);

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, self->font_tex);
	glUniform1i(self->vt_shader_font, 0);

	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, self->drcs_tex);
	if(self->vt->drcs_dirty) {
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, DRCS_WIDTH, DRCS_HEIGHT, GL_RED_INTEGER, GL_UNSIGNED_BYTE,
				(GLvoid*) self->vt->drcs);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		self->vt->drcs_dirty = 0;
	}
	glUniform1i(self->vt_shader_drcs, 1);

	VT220CELL* text = altscreen ? self->altscreen->text : self->vt->text;

	glActiveTexture(GL_TEXTURE2);
	glBindTexture(GL_TEXTURE_2D, self->text_tex);
	if(resize) {
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16UI, self->vt->columns, TEXT_HEIGHT, 0, GL_RG_INTEGER, GL_UNSIGNED_SHORT,
				(GLvoid*) text);
	} else {
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, self->vt->columns, TEXT_HEIGHT, GL_RG_INTEGER, GL_UNSIGNED_SHORT,
				(GLvoid*) text);
	}
	glUniform1i(self->vt_shader_text, 2);

	char* lineattr = altscreen ? self->altscreen->lineattr : self->vt->line_attributes;

	glActiveTexture(GL_TEXTURE3);
	glBindTexture(GL_TEXTURE_2D, self->line_attrib_tex);
	glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, TEXT_HEIGHT, 1, GL_RED_INTEGER, GL_UNSIGNED_BYTE,
			(GLvoid*) lineattr);
	glUniform1i(self->vt_shader_line_attributes, 3);
	GL_ERROR();

	glActiveTexture(GL_TEXTURE4);
	glBindTexture(GL_TEXTURE_2D, self->setup_text_tex);
	if(resize) {
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16UI, self->vt->columns, SETUP_TEXT_HEIGHT, 0, GL_RG_INTEGER,
				GL_UNSIGNED_SHORT, (GLvoid*) self->vt->setup.text);
	} else {
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, self->vt->columns, SETUP_TEXT_HEIGHT, GL_RG_INTEGER, GL_UNSIGNED_SHORT,
				(GLvoid*) self->vt->setup.text);
	}
	glUniform1i(self->vt_shader_setup_text, 4);
	GL_ERROR();

	glActiveTexture(GL_TEXTURE5);
	glBindTexture(GL_TEXTURE_2D, self->setup_line_attrib_tex);
	glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SETUP_TEXT_HEIGHT, 1, GL_RED_INTEGER, GL_UNSIGNED_BYTE,
			(GLvoid*) self->vt->setup.line_attributes);
	glUniform1i(self->vt_shader_setup_line_attributes, 5);
	GL_ERROR();

	glActiveTexture(GL_TEXTURE6);
	glBindTexture(GL_TEXTURE_2D, self->scroll_tex);
	if(resize) {
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16UI, self->vt->columns, 1, 0, GL_RG_INTEGER, GL_UNSIGNED_SHORT,
				(GLvoid*) self->vt->scroll_text);
	} else {
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, self->vt->columns, 1, GL_RG_INTEGER, GL_UNSIGNED_SHORT,
				(GLvoid*) self->vt->scroll_text);
	}
	glUniform1i(self->vt_shader_scroll_text, 6);
	GL_ERROR();

	glUniform2ui(self->vt_shader_text_size, self->vt->columns, self->vt->lines);
	if(altscreen) {
		u32 mode = self->vt->mode & ~DECTCEM;
		if(self->altscreen->cursor) {
			mode |= DECTCEM;
		}

		glUniform2ui(self->vt_shader_cursor, self->altscreen->cursor_x, self->altscreen->cursor_y);
		glUniform1ui(self->vt_shader_mode, mode);
	} else {
		glUniform2ui(self->vt_shader_cursor, self->vt->cursor_x, self->vt->cursor_y);
		glUniform1ui(self->vt_shader_mode, self->vt->mode);
	}
	glUniform1f(self->vt_shader_cursor_time, self->vt->cursor_time / 1000.0f);
	glUniform1f(self->vt_shader_blink_time, self->blink_time / 1000.0f);
	glUniform1ui(self->vt_shader_in_setup, self->vt->in_setup);
	glUniform1ui(self->vt_shader_block_cursor, self->vt->config.cursor_style == VT220_CURSOR_STYLE_BLOCK_CURSOR);
	glUniform1f(self->vt_shader_intensity, self->intensity);

	// smooth scroll handling
	if(altscreen) {
		glUniform1i(self->vt_shader_scrolling, 0);
	} else {
		glUniform1i(self->vt_shader_scrolling, self->vt->scrolling);
	}
	glUniform1ui(self->vt_shader_scroll_attributes, self->vt->scroll_attributes);
	glUniform1f(self->vt_shader_scroll_time, self->vt->scroll_time / 1000.0f);
	glUniform1ui(self->vt_shader_margin_top, self->vt->margin_top);
	glUniform1ui(self->vt_shader_margin_bottom, self->vt->margin_bottom);
	GL_ERROR();

	glBindVertexArray(self->quad_vao);
	glDrawArrays(GL_TRIANGLES, 0, QUAD_VTX_CNT);
	GL_ERROR();

	// unbind textures
	for(unsigned int i = 0; i < 7; i++) {
		glActiveTexture(GL_TEXTURE0 + i);
		glBindTexture(GL_TEXTURE_2D, 0);
	}

	GL_ERROR();
}

void VTRenderBlur(VTRenderer* self)
{
	unsigned int width = self->vt->mode & DECCOLM ? SCREEN_WIDTH_132 : SCREEN_WIDTH_80;
	bool resize = !!(self->vt->mode & DECCOLM) != self->was_132col;

	if(resize) {
		for(unsigned int i = 0; i < 2; i++) {
			glBindTexture(GL_TEXTURE_2D, self->blur_tex[i]);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, BLUR_HEIGHT, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
		}
	}

	// PASS 0: render horizontal blur
	glBindFramebuffer(GL_FRAMEBUFFER, self->blur_fb[0]);
	glClear(GL_COLOR_BUFFER_BIT);
	glViewport(0, 0, width, BLUR_HEIGHT);

	glUseProgram(self->blur_shader);

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, self->vt_tex);

	glUniform1i(self->blur_shader_tex, 0);
	glUniform2f(self->blur_shader_dir, 1.0f, 0.0f);

	glBindVertexArray(self->quad_vao);
	glDrawArrays(GL_TRIANGLES, 0, QUAD_VTX_CNT);

	// PASS 1: render vertical blur
	glBindFramebuffer(GL_FRAMEBUFFER, self->blur_fb[1]);
	glClear(GL_COLOR_BUFFER_BIT);

	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, self->blur_tex[0]);

	glUniform2f(self->blur_shader_dir, 0.0f, 1.0f);

	glBindVertexArray(self->quad_vao);
	glDrawArrays(GL_TRIANGLES, 0, QUAD_VTX_CNT);

	// run final blur passes
	// TODO: figure out the best parameters for this
	const float spread = 1.0f;
	for(unsigned int i = 0; i < 1; i++) {
		// PASS 2: render horizontal blur
		glBindFramebuffer(GL_FRAMEBUFFER, self->blur_fb[0]);
		glClear(GL_COLOR_BUFFER_BIT);

		glUseProgram(self->blur_shader);

		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, self->blur_tex[1]);

		glUniform1i(self->blur_shader_tex, 0);
		glUniform2f(self->blur_shader_dir, spread, 0.0f);

		glBindVertexArray(self->quad_vao);
		glDrawArrays(GL_TRIANGLES, 0, QUAD_VTX_CNT);

		// PASS 3: render vertical blur
		glBindFramebuffer(GL_FRAMEBUFFER, self->blur_fb[1]);
		glClear(GL_COLOR_BUFFER_BIT);

		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, self->blur_tex[0]);

		glUniform2f(self->blur_shader_dir, 0.0f, spread);

		glBindVertexArray(self->quad_vao);
		glDrawArrays(GL_TRIANGLES, 0, QUAD_VTX_CNT);
	}

	// unbind texture
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, 0);
}

void VTCreateBuffers(VTRenderer* self)
{
	glGenVertexArrays(1, &self->quad_vao);
	glBindVertexArray(self->quad_vao);

	GLuint loc = 0;

	glGenBuffers(1, &self->quad_vbo);
	glBindBuffer(GL_ARRAY_BUFFER, self->quad_vbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof(quad_vertices), quad_vertices, GL_STATIC_DRAW);

	glEnableVertexAttribArray(loc);
	glVertexAttribPointer(loc , 3, GL_FLOAT, GL_FALSE, 0, 0);
}

void VTCreateFontTexture(VTRenderer* self)
{
	glGenTextures(1, &self->font_tex);
	glBindTexture(GL_TEXTURE_2D, self->font_tex);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, FONT_WIDTH, FONT_HEIGHT, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, vt220font);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	GL_ERROR();
	glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
}

void VTCreateDRCSTexture(VTRenderer* self)
{
	glGenTextures(1, &self->drcs_tex);
	glBindTexture(GL_TEXTURE_2D, self->drcs_tex);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, DRCS_WIDTH, DRCS_HEIGHT, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, self->vt->drcs);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	GL_ERROR();
	glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
}

void VTCreateTextTexture(VTRenderer* self)
{
	// normal mode
	glGenTextures(1, &self->text_tex);
	glBindTexture(GL_TEXTURE_2D, self->text_tex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16UI, TEXT_WIDTH, TEXT_HEIGHT, 0, GL_RG_INTEGER, GL_UNSIGNED_SHORT, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

	glGenTextures(1, &self->line_attrib_tex);
	glBindTexture(GL_TEXTURE_2D, self->line_attrib_tex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, TEXT_HEIGHT, 1, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	GL_ERROR();

	// setup mode
	glGenTextures(1, &self->setup_text_tex);
	glBindTexture(GL_TEXTURE_2D, self->setup_text_tex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16UI, TEXT_WIDTH, SETUP_TEXT_HEIGHT, 0, GL_RG_INTEGER, GL_UNSIGNED_SHORT, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

	glGenTextures(1, &self->setup_line_attrib_tex);
	glBindTexture(GL_TEXTURE_2D, self->setup_line_attrib_tex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, SETUP_TEXT_HEIGHT, 1, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	GL_ERROR();

	// smooth scroll
	glGenTextures(1, &self->scroll_tex);
	glBindTexture(GL_TEXTURE_2D, self->scroll_tex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16UI, TEXT_WIDTH, 1, 0, GL_RG_INTEGER, GL_UNSIGNED_SHORT, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

void VTCreateFrameBuffer(VTRenderer* self)
{
	glGenFramebuffers(1, &self->vt_fb);
	glGenTextures(1, &self->vt_tex);

	glBindTexture(GL_TEXTURE_2D, self->vt_tex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SCREEN_WIDTH_80, SCREEN_HEIGHT, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

	glBindFramebuffer(GL_FRAMEBUFFER, self->vt_fb);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, self->vt_tex, 0);

	if(glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
		printf("error configuring framebuffer\n");
		exit(1);
	}

	GL_ERROR();
}

void VTCreateBlurFrameBuffer(VTRenderer* self)
{
	glGenFramebuffers(2, self->blur_fb);
	glGenTextures(2, self->blur_tex);

	for(unsigned int i = 0; i < 2; i++) {
		glBindTexture(GL_TEXTURE_2D, self->blur_tex[i]);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, BLUR_WIDTH_80, BLUR_HEIGHT, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

		glBindFramebuffer(GL_FRAMEBUFFER, self->blur_fb[i]);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, self->blur_tex[i], 0);

		if(glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
			printf("error configuring framebuffer\n");
			exit(1);
		}
	}
}

GLuint VTCompileShader(GLuint type, const char* src)
{
	GLuint shader = glCreateShader(type);
	glShaderSource(shader, 1, &src, 0);
	glCompileShader(shader);

	GLint compiled = 0;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
	if(compiled == GL_FALSE) {
		GLint len = 0;
		glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);

		if(!len) {
			printf("Failed to retrieve shader compilation error log\n");
			exit(1);
		}

		char* log = (char*) malloc(len);
		glGetShaderInfoLog(shader, len, &len, log);
		glDeleteShader(shader);

		printf("Failed to compile shader:\n%s\n", log);
		free(log);

		exit(1);
	} else {
		GLint len = 0;
		glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);

		if(len) {
			char* log = (char*) malloc(len);
			glGetShaderInfoLog(shader, len, &len, log);
			// emscripten shit can't get this right
			if(len) {
				printf("shader compilation log:\n%s\n", log);
			}
			free(log);
		}
	}

	return shader;
}

GLuint VTCreateShader(const char* vs_src, const char* fs_src)
{
	GLuint vs = VTCompileShader(GL_VERTEX_SHADER, vs_src);
	GLuint fs = VTCompileShader(GL_FRAGMENT_SHADER, fs_src);

	GLuint shader = glCreateProgram();

	glAttachShader(shader, vs);
	glAttachShader(shader, fs);
	glLinkProgram(shader);

	GLint linked = 0;
	glGetProgramiv(shader, GL_LINK_STATUS, &linked);
	if(linked == GL_FALSE) {
		GLint len = 0;
		glGetProgramiv(shader, GL_INFO_LOG_LENGTH, &len);

		if(!len) {
			printf("Faild to retrieve shader linking error log\n");
			exit(1);
		}

		char* log = (char*) malloc(len);
		glGetProgramInfoLog(shader, len, &len, log);

		glDeleteProgram(shader);
		glDeleteShader(vs);
		glDeleteShader(fs);

		printf("Failed to link shader:\n%s\n", log);

		free(log);
		exit(1);
	} else {
		GLint len = 0;
		glGetProgramiv(shader, GL_INFO_LOG_LENGTH, &len);

		if(len) {
			char* log = (char*) malloc(len);
			glGetProgramInfoLog(shader, len, &len, log);

			// emscripten shit can't get this right
			if(len) {
				printf("Shader linking error log:\n%s\n", log);
			}

			free(log);
		}
	}

	glDetachShader(shader, vs);
	glDetachShader(shader, fs);

	glDeleteShader(vs);
	glDeleteShader(fs);

	return shader;
}
