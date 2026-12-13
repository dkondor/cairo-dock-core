/**
* This file is a part of the Cairo-Dock project
*
* Copyright : (C) see the 'copyright' file.
* E-mail    : see the 'copyright' file.
*
* This program is free software; you can redistribute it and/or
* modify it under the terms of the GNU General Public License
* as published by the Free Software Foundation; either version 3
* of the License, or (at your option) any later version.
*
* This program is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
* GNU General Public License for more details.
* You should have received a copy of the GNU General Public License
* along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#define _GNU_SOURCE // O_CLOEXEC
#include <math.h>
// #include <GL/gl.h>
// #include <GL/glu.h>  // gluLookAt -- TODO: remove!

#include <GLES/gl.h>
#include <GLES/glext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

#include <sys/stat.h>
#include <fcntl.h>
#include <sys/mman.h>

#include "cairo-dock-log.h"
#include "cairo-dock-utils.h"  // cairo_dock_string_contains
#include "cairo-dock-icon-facility.h"  // cairo_dock_get_icon_extent
#include "cairo-dock-draw-opengl.h"
#include "cairo-dock-desktop-manager.h"  // desktop dimensions

#include "cairo-dock-opengl-priv.h"

// public (manager, config, data)
CairoDockGLConfig g_openglConfig = {0};
gboolean g_bUseOpenGL = FALSE;


// private
static GldiGLManagerBackend s_backend = {0};

static GdkGLContext *s_pContext = NULL; // context for general stuff

gboolean gldi_gl_backend_init ()
{
	GError *err = NULL;
	g_bUseOpenGL = gdk_display_prepare_gl (gdk_display_get_default(), &err);
	if (!g_bUseOpenGL)
	{
		cd_warning ("OpenGL is unavailable:\n\t%s", err->message);
		g_error_free (err);
		return FALSE;
	}
	
	GdkGLContext *context = gdk_display_create_gl_context (gdk_display_get_default (), &err);
	if (!context)
	{
		cd_warning ("Error creating OpenGL context:\n\t%s", err->message);
		g_error_free (err);
		g_bUseOpenGL = FALSE;
		return FALSE;
	}
	
	gdk_gl_context_set_allowed_apis (context, GDK_GL_API_GLES);
	gdk_gl_context_set_required_version (context, 2, 0);
	g_bUseOpenGL = gdk_gl_context_realize (context, &err);
	if (!g_bUseOpenGL)
	{
		cd_warning ("Error creating OpenGL context:\n\t%s", err->message);
		g_error_free (err);
		g_object_unref (context);
		return FALSE;
	}
	else s_pContext = context;
	
	gboolean ret = gldi_gl_init_drawing ();
	if (!ret)
	{
		g_object_unref (context);
		context = NULL;
		g_bUseOpenGL = FALSE;
	}
	
	return ret;
}

void gldi_gl_backend_deactivate (void)
{
	if (g_bUseOpenGL)
	{
		gldi_gl_deactivate_drawing ();
		g_object_unref (s_pContext);
		s_pContext = NULL;
	}
	g_bUseOpenGL = FALSE;
}

gboolean gldi_gl_offscreen_context_make_current (void)
{
	if (s_pContext)
	{
		gdk_gl_context_make_current (s_pContext);
		return TRUE; //!! TODO: no error checking?
	}
	return FALSE;
}

gchar *gldi_gl_get_version (void)
{
	if (!g_bUseOpenGL) return NULL;
	g_return_val_if_fail (s_pContext != NULL, NULL);
	
	int major, minor;
	gdk_gl_context_get_version (s_pContext, &major, &minor);
	GdkGLAPI api = gdk_gl_context_get_api (s_pContext);
	return g_strdup_printf ("OpenGL%s %d.%d", api == GDK_GL_API_GLES ? " ES" : "", major, minor);
}

static GLuint _compile_shader (const char *src, size_t len, int iType, const char *fn)
{
	GLint len2 = 0;
	if (len)
	{
		cd_return_val_if_fail (len < INT_MAX, 0);
		len2 = (GLint)len;
	}
	
	GLuint ret = glCreateShader (iType);
	glShaderSource (ret, 1, &src, len ? &len2 : NULL);
	glCompileShader (ret);
	
	int st;
	glGetShaderiv (ret, GL_COMPILE_STATUS, &st);
	if (st == GL_FALSE)
	{
		int len;
		glGetShaderiv (ret, GL_INFO_LOG_LENGTH, &len);
		char *tmp = g_new (char, len);
		glGetShaderInfoLog (ret, len, NULL, tmp);
		if (fn) cd_warning ("Error compiling shader (%s):\n\t%s", fn, tmp);
		else cd_warning ("Error compiling shader:\n\t%s", tmp);
		g_free (tmp);
		glDeleteShader (ret);
		return 0;
	}

	return ret;
}

GLuint _create_program (GLuint vs, GLuint fs, gchar **err)
{
	GLuint pr = glCreateProgram ();
	glAttachShader (pr, vs);
	glAttachShader (pr, fs);
	glLinkProgram (pr);

	// Detach and delete shaders: program already contains them, no need to keep them around.
	glDetachShader (pr, vs);
	glDetachShader (pr, fs);
	glDeleteShader (vs);
	glDeleteShader (fs);
	
	int st;
	glGetProgramiv (pr, GL_LINK_STATUS, &st);
	if (st == GL_FALSE)
	{
		int len;
		glGetProgramiv (pr, GL_INFO_LOG_LENGTH, &len);
		char *tmp = g_new (char, len);
		glGetProgramInfoLog (pr, len, NULL, tmp);
		*err = tmp;
		glDeleteProgram (pr);
		return 0;
	}
	
	return pr;
}

GLuint gldi_gl_create_program (const char *cVertexShader, size_t uVLen, const char *cFragmentShader, size_t uFLen)
{
	GLuint vs = _compile_shader (cVertexShader, uVLen, GL_VERTEX_SHADER, NULL);
	if (!vs) return 0; // warning already shown
	GLuint fs = _compile_shader (cFragmentShader, uFLen, GL_FRAGMENT_SHADER, NULL);
	if (!fs)
	{
		glDeleteShader (vs);
		return 0;
	}
	
	char *err = NULL;
	GLuint ret = _create_program (vs, fs, &err); // fs and vs are deleted here
	if (!ret)
	{
		cd_warning ("Error linking OpenGL program:\n\t%s", err);
		g_free (err);
	}
	
	return ret;
}


static void *_open_shader_src (const char *fn, size_t *len)
{
	int f = open (fn, O_CLOEXEC | O_RDONLY);
	if (f == -1)
	{
		cd_warning ("Cannot open shader source file: %s", fn);
		return NULL;
	}
	
	struct stat st;
	if (fstat (f, &st))
	{
		cd_warning ("Cannot stat shader source file: %s", fn);
		close (f);
		return NULL;
	}
	
	*len = st.st_size;
	
	void *ret = mmap (NULL, st.st_size, PROT_READ, MAP_SHARED, f, 0);
	close (f);
	return ret;
}

GLuint gldi_gl_create_program_from_files (const char *cVertexShaderFn, const char *cFragmentShaderFn)
{
	size_t vlen, flen;
	GLuint ret = 0;
	void *vert_source = _open_shader_src (cVertexShaderFn, &vlen);
	void *frag_source = _open_shader_src (cFragmentShaderFn, &flen);
	if (! (vert_source && frag_source)) goto out; // warning already shown
	
	GLuint vs = _compile_shader ((const char*)vert_source, vlen, GL_VERTEX_SHADER, cVertexShaderFn);
	if (!vs) goto out; // warning already shown
	GLuint fs = _compile_shader ((const char*)frag_source, flen, GL_FRAGMENT_SHADER, cFragmentShaderFn);
	if (!fs)
	{
		glDeleteShader (vs);
		goto out;
	}
	
	char *err = NULL;
	ret = _create_program (vs, fs, &err); // fs and vs are deleted here
	if (!ret)
	{
		cd_warning ("Error linking OpenGL program (sources: %s -- %s):\n\t%s", cVertexShaderFn, cFragmentShaderFn, err);
		g_free (err);
	}
	
out:
	if (vert_source) munmap (vert_source, vlen);
	if (frag_source) munmap (frag_source, flen);
	
	return ret;
}




/**********************************************************************/

static inline gint _get_scale_factor (GldiContainer *pContainer)
{
	gint ret = 1;
	if (pContainer)
	{
		GdkSurface *pSurface = gldi_container_get_gdk_window (pContainer);
		if (pSurface) ret = gdk_surface_get_scale_factor (pSurface);
	}
	return ret;
}


static inline void _set_perspective_view (int iWidth, int iHeight, int scale)
{
	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	gluPerspective(60.0, 1.0*(GLfloat)iWidth/(GLfloat)iHeight, 1., 4*iHeight);
	glViewport(0, 0, iWidth * scale, iHeight * scale);
	glMatrixMode (GL_MODELVIEW);
	
	glLoadIdentity ();
	///gluLookAt (0, 0, 3., 0, 0, 0., 0.0f, 1.0f, 0.0f);
	///glTranslatef (0., 0., -iHeight*(sqrt(3)/2) - 1);
	gluLookAt (iWidth/2, iHeight/2, 3.,  // eye position
		iWidth/2, iHeight/2, 0.,  // center position
		0.0f, 1.0f, 0.0f);  // up direction
	glTranslatef (iWidth/2, iHeight/2, -iHeight*(sqrt(3)/2) - 1);
}
void gldi_gl_container_set_perspective_view (GldiContainer *pContainer)
{
	int w, h;
	if (pContainer->bIsHorizontal)
	{
		w = pContainer->iWidth;
		h = pContainer->iHeight;
	}
	else
	{
		w = pContainer->iHeight;
		h = pContainer->iWidth;
	}
	gint scale = _get_scale_factor (pContainer);
	
	_set_perspective_view (w, h, scale);
	// pContainer->bPerspectiveView = TRUE;
}

void gldi_gl_container_set_perspective_view_for_icon (Icon *pIcon)
{
	int w, h;
	cairo_dock_get_icon_extent (pIcon, &w, &h);
	gint scale = _get_scale_factor (pIcon->pContainer);
	_set_perspective_view (w, h, scale);
}

static inline void _set_ortho_view (int iWidth, int iHeight)
{
	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	glOrtho(0, iWidth, 0, iHeight, 0.0, 500.0);
	glViewport(0, 0, iWidth, iHeight);
	glMatrixMode (GL_MODELVIEW);
	
	glLoadIdentity ();
	gluLookAt (iWidth/2, iHeight/2, 3.,  // eye position
		iWidth/2, iHeight/2, 0.,  // center position
		0.0f, 1.0f, 0.0f);  // up direction
	glTranslatef (iWidth/2, iHeight/2, - iHeight/2);
}
void gldi_gl_container_set_ortho_view (GldiContainer *pContainer)
{
	int w, h;
	if (pContainer->bIsHorizontal)
	{
		w = pContainer->iWidth;
		h = pContainer->iHeight;
	}
	else
	{
		w = pContainer->iHeight;
		h = pContainer->iWidth;
	}
	gint scale = _get_scale_factor (pContainer);
	
	_set_ortho_view (w * scale, h * scale);
	// pContainer->bPerspectiveView = FALSE;
}

void gldi_gl_container_set_ortho_view_for_icon (Icon *pIcon)
{
	int w, h;
	cairo_dock_get_icon_extent (pIcon, &w, &h);
	gint scale = _get_scale_factor (pIcon->pContainer);
	_set_ortho_view (w * scale, h * scale);
}



gboolean gldi_gl_container_make_current (GldiContainer *pContainer)
{
	if (s_backend.container_make_current)
		return s_backend.container_make_current (pContainer);
	return FALSE;
}


static void _apply_desktop_background (GldiContainer *pContainer)
{
//	if (! g_pFakeTransparencyDesktopBg || g_pFakeTransparencyDesktopBg->iTexture == 0)
		return ;
/*	
	glPushMatrix ();
	gboolean bSetPerspective = pContainer->bPerspectiveView;
	if (bSetPerspective)
		gldi_gl_container_set_ortho_view (pContainer);
	glLoadIdentity ();
	_cairo_dock_enable_texture ();
	_cairo_dock_set_blend_source ();
	_cairo_dock_set_alpha (1.);
	glBindTexture (GL_TEXTURE_2D, g_pFakeTransparencyDesktopBg->iTexture);
	
	double x, y, w, h, W, H;
	W = gldi_desktop_get_width();
	H = gldi_desktop_get_height();
	if (pContainer->bIsHorizontal)
	{
		w = pContainer->iWidth;
		h = pContainer->iHeight;
		x = pContainer->iWindowPositionX;
		y = pContainer->iWindowPositionY;
	}
	else
	{
		h = pContainer->iWidth;
		w = pContainer->iHeight;
		y = pContainer->iWindowPositionX;
		x = pContainer->iWindowPositionY;
	}
	
	glBegin(GL_QUADS);
	glTexCoord2f ((x + 0) / W, (y + 0) / H);
	glVertex3f (0., h, 0.);  // Top Left.
	
	glTexCoord2f ((x + w) / W, (y + 0) / H);
	glVertex3f (w, h, 0.);  // Top Right
	
	glTexCoord2f ((x + w) / W, (y + h) / H);
	glVertex3f (w, 0., 0.);  // Bottom Right
	
	glTexCoord2f ((x + 0.) / W, (y + h) / H);
	glVertex3f (0., 0., 0.);  // Bottom Left
	glEnd();
	
	_cairo_dock_disable_texture ();
	if (bSetPerspective)
		gldi_gl_container_set_perspective_view (pContainer);
	glPopMatrix (); */
}

gboolean gldi_gl_container_begin_draw_full (GldiContainer *pContainer, GdkRectangle *pArea, gboolean bClear)
{
	if (! gldi_gl_container_make_current (pContainer))
		return FALSE;
	
	glLoadIdentity ();
	gint scale = _get_scale_factor (pContainer);
	glScalef (scale, scale, 1.f);
	
	if (pArea != NULL)
	{
		glEnable (GL_SCISSOR_TEST);  // ou comment diviser par 4 l'occupation CPU !
		glScissor ((int) pArea->x,
			(int) (pContainer->bIsHorizontal ? pContainer->iHeight : pContainer->iWidth) -
				pArea->y - pArea->height,  // lower left corner of the scissor box.
			(int) pArea->width,
			(int) pArea->height);
	}
	
	if (bClear)
	{
		glClear (GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		_apply_desktop_background (pContainer);
	}
	
	return TRUE;
}

void gldi_gl_container_end_draw (GldiContainer *pContainer)
{
	glDisable (GL_SCISSOR_TEST);
	if (s_backend.container_end_draw)
		s_backend.container_end_draw (pContainer);
}

void gldi_gl_container_init (GldiContainer *pContainer)
{
	if (g_bUseOpenGL && s_backend.container_init)
		s_backend.container_init (pContainer);
}

void gldi_gl_container_resized (GldiContainer *pContainer, int iWidth, int iHeight)
{
	if (g_bUseOpenGL && s_backend.container_resized)
		s_backend.container_resized (pContainer, iWidth, iHeight);
}

void gldi_gl_container_finish (GldiContainer *pContainer)
{
	if (g_bUseOpenGL && s_backend.container_finish)
		s_backend.container_finish (pContainer);
}

#ifdef HAVE_X11
GLuint gldi_gl_texture_from_pixmap (Window Xid, Pixmap iBackingPixmap)
{
	if (g_bUseOpenGL && s_backend.texture_from_pixmap)
		return s_backend.texture_from_pixmap (Xid, iBackingPixmap);
	return 0;
}
#endif

