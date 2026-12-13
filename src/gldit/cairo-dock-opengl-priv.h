/*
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

#ifndef __CAIRO_DOCK_OPENGL_PRIV__
#define  __CAIRO_DOCK_OPENGL_PRIV__

#include <glib.h>

#include "cairo-dock-opengl.h"

#ifdef HAVE_X11
#include <X11/Xlib.h>
#endif

G_BEGIN_DECLS

/**
*@file cairo-dock-opengl-priv.h This class manages the OpenGL backend and context.
*/

/// This structure summarizes the available OpenGL configuration on the system.
struct _CairoDockGLConfig {
	gboolean bIndirectRendering;
	gboolean bAlphaAvailable;
	gboolean bStencilBufferAvailable;
	gboolean bAccumBufferAvailable;
	gboolean bFboAvailable;
	gboolean bNonPowerOfTwoAvailable;
};

struct _GldiGLManagerBackend {
	gboolean (*init) (gboolean bForceOpenGL);
	void (*stop) (void);
	gboolean (*container_make_current) (GldiContainer *pContainer);
	gboolean (*offscreen_make_current) (void);
	void (*container_end_draw) (GldiContainer *pContainer);
	void (*container_init) (GldiContainer *pContainer);
	void (*container_finish) (GldiContainer *pContainer);
	void (*container_resized) (GldiContainer *pContainer, int iWidth, int iHeight);
	const gchar *name;
#ifdef HAVE_X11
	GLuint (*texture_from_pixmap) (Window Xid, Pixmap iBackingPixmap);
#else
	gpointer unused; // note: not sure if it is important to keep the same layout
#endif
};
	


  /////////////
 // BACKEND //
/////////////
/** Initialize the OpenGL backend and check that it is usable.
*@return TRUE if OpenGL is usable. The global variable g_bUseOpenGL is set to the same value.
*/
gboolean gldi_gl_backend_init ();

/** Stops OpenGL related functionality. OpenGL rendering will not be available after this call. */
void gldi_gl_backend_deactivate (void);

/** Gets the version of the OpenGL implementation in use (if any).
*@return a string with the OpenGL implementation type (currently always ES) and version or NULL if unavailable. The caller should free this with g_free().
*/
gchar *gldi_gl_get_version (void);

/** Initialize common drawing facilities, including the compilation of shaders used for common rendering tasks.
*@return whether initialization was successful; in case FALSE is returned, even basic OpenGL drawing will not work
*
* Note: this function is implemented in cairo-dock-draw-opengl.c.
*/
gboolean gldi_gl_init_drawing ();

/** Free up resources used by common OpenGL drawing facilities (shader, some buffers).
*
* Note: this function is implemented in cairo-dock-draw-opengl.c.
*/
void gldi_gl_deactivate_drawing (void);

void gldi_gl_manager_register_backend (GldiGLManagerBackend *pBackend);


#ifdef HAVE_X11
GLuint gldi_gl_texture_from_pixmap (Window Xid, Pixmap iBackingPixmap);
#endif


  ///////////////
 // CONTAINER //
///////////////

/** Make a Container's OpenGL context the current one.
*@param pContainer the container
*@return TRUE if the Container's context is now the current one.
*/
gboolean gldi_gl_container_make_current (GldiContainer *pContainer);

/** Try to make current an OpenGL context that is not associated with any
*container, but is suitable for rendering to offscreen targets (i.e. textures).
*The caller must attach an FBO and a texture before rendering.
*@return TRUE if a context was successfully set up.
*/
gboolean gldi_gl_offscreen_context_make_current (void);

/** Start drawing on a Container's OpenGL context.
*@param pContainer the container
*@param pArea optional area to clip the drawing (NULL to draw on the whole Container)
*@param bClear whether to clear the color buffer or not
*/
gboolean gldi_gl_container_begin_draw_full (GldiContainer *pContainer, GdkRectangle *pArea, gboolean bClear);

/** Start drawing on a Container's OpenGL context (draw on the whole Container and clear buffers).
*@param pContainer the container
*/
#define gldi_gl_container_begin_draw(pContainer) gldi_gl_container_begin_draw_full (pContainer, NULL, TRUE)

/** Ends the drawing on a Container's OpenGL context.
*@param pContainer the container
*/
void gldi_gl_container_end_draw (GldiContainer *pContainer);


/** Set a shared default-initialized GL context on a window.
*@param pContainer the container, not yet realized.
*/
void gldi_gl_container_init (GldiContainer *pContainer);

/** Should be called when the window is resized so that the
 *  associated EGL surface can be resized -- needed on Wayland,
 * 	pContainer->iWidth and iHeight should be set to the desired
 *  new size */
void gldi_gl_container_resized (GldiContainer *pContainer, int iWidth, int iHeight);

void gldi_gl_container_finish (GldiContainer *pContainer);

G_END_DECLS
#endif
