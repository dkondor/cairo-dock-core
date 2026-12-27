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

#include <math.h>
#include <GL/gl.h>

#include "cairo-dock-icon-facility.h"
#include "cairo-dock-log.h"
#include "cairo-dock-dock-facility.h"  // cairo_dock_get_first_drawn_element_linear
#include "cairo-dock-applications-priv.h"  // myTaskbarParam.fVisibleAppliAlpha, .iMinimizedWindowRenderType
#include "cairo-dock-windows-manager.h"
#include "cairo-dock-separator-manager.h"
#include "cairo-dock-applet-manager.h"
#include "cairo-dock-dock-manager.h"
#include "cairo-dock-animations.h"
#include "cairo-dock-overlay.h"
#include "cairo-dock-style-manager.h"
#include "cairo-dock-image-buffer.h"
#include "cairo-dock-opengl-path.h"
#include "cairo-dock-opengl-priv.h"

#include "cairo-dock-draw-opengl.h"
#include "cairo-dock-draw.h" // cairo_dock_render_one_icon

#include "texture-gradation.h"
#define RADIAN (G_PI / 180.0)  // Conversion Radian/Degres
#define DELTA_ROUND_DEGREE 3

extern GLuint g_pGradationTexture[2];

extern GldiContainer *g_pPrimaryContainer;

extern CairoDockImageBuffer g_pVisibleZoneBuffer;

extern gboolean g_bUseOpenGL;
extern CairoDockGLConfig g_openglConfig;

extern gboolean g_bEasterEggs;



static const GLfloat s_vertex_coords[] = {
  1.f,  1.f,
  1.f, -1.f,
 -1.f, -1.f,
 -1.f,  1.f,
};


static GLuint s_rect_program = 0;
static GLuint s_attrib_r;
static GLuint s_vp_r;
static GLuint s_sq_r;
static GLuint s_tr_r;
static GLuint s_fill_color_r;
static GLuint s_line_color_r;
static GLuint s_lw_r;
static GLuint s_rr_r;

static GLuint s_tex_program = 0;
static GLuint s_attrib_t;
static GLuint s_tr_t;
static GLuint s_alpha_t;
static GLuint s_tex_loc;

static GLuint s_vertex_buffer = 0;

gboolean gldi_gl_init_drawing ()
{
	cd_return_val_if_fail (s_rect_program == 0, TRUE); // already initialized 
	
	cd_return_val_if_fail (gldi_gl_offscreen_context_make_current (), FALSE);
	
	s_rect_program = gldi_gl_create_program_from_files (GLDI_SHARE_DATA_DIR"/shaders/base_vert.glsl", GLDI_SHARE_DATA_DIR"/shaders/rect_frag.glsl");
	if (!s_rect_program) return FALSE; // warning already shown
	
	s_tex_program = gldi_gl_create_program_from_files (GLDI_SHARE_DATA_DIR"/shaders/base_vert.glsl", GLDI_SHARE_DATA_DIR"/shaders/base_frag.glsl");
	if (!s_tex_program)
	{
		glDeleteProgram (s_rect_program);
		s_rect_program = 0;
		return FALSE; // warning already shown
	}
	
	s_vp_r = glGetUniformLocation (s_rect_program, "vp");
	s_sq_r = glGetUniformLocation (s_rect_program, "square");
	s_lw_r = glGetUniformLocation (s_rect_program, "border");
	s_tr_r = glGetUniformLocation (s_rect_program, "tr");
	s_fill_color_r = glGetUniformLocation (s_rect_program, "fill_color");
	s_line_color_r = glGetUniformLocation (s_rect_program, "line_color");
	s_rr_r = glGetUniformLocation (s_rect_program, "r");
	s_attrib_r = glGetAttribLocation (s_rect_program, "position");
	
	s_tr_t = glGetUniformLocation (s_tex_program, "tr");
	s_alpha_t = glGetUniformLocation (s_tex_program, "aa");
	s_tex_loc = glGetUniformLocation (s_tex_program, "tex");
	s_attrib_t = glGetAttribLocation (s_tex_program, "position");
	
	glGenBuffers (1, &s_vertex_buffer);
	glBindBuffer (GL_ARRAY_BUFFER, s_vertex_buffer);
	glBufferData (GL_ARRAY_BUFFER, sizeof (s_vertex_coords), s_vertex_coords, GL_STATIC_DRAW);
	glBindBuffer (GL_ARRAY_BUFFER, 0);

	return TRUE;
}

void gldi_gl_deactivate_drawing ()
{
	cd_return_if_fail (s_rect_program != 0); // already deactivated or not initialized
	
	cd_return_if_fail (gldi_gl_offscreen_context_make_current ());
	
	glDeleteProgram (s_rect_program);
	glDeleteProgram (s_tex_program);
	glDeleteBuffers (1, &s_vertex_buffer);
	
	s_rect_program = 0;
	s_tex_program = 0;
	s_vertex_buffer = 0;
}


static GLuint _create_texture_from_raw_data (const guchar *pTextureRaw, int iWidth, int iHeight, GLuint iTexture)
{
	if (!gldi_gl_offscreen_context_make_current ()) return 0; // to ensure we have a valid OpenGL context
	
	if (!iTexture) glGenTextures(1, &iTexture);
	if (!iTexture) return 0;
	
	glBindTexture(GL_TEXTURE_2D, iTexture);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA, iWidth, iHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, pTextureRaw);
	glBindTexture (GL_TEXTURE_2D, 0);
	
	return iTexture;
}

static GLuint _create_texture_from_surface (cairo_surface_t *pImageSurface, int *pWidth, int *pHeight, GLuint iTexture)
{
	const int w = cairo_image_surface_get_width (pImageSurface);
	const int h = cairo_image_surface_get_height (pImageSurface);
	const size_t s = cairo_image_surface_get_stride (pImageSurface);
	guchar *data = cairo_image_surface_get_data (pImageSurface);
	//g_print ("%s (%dx%d)\n", __func__, w, h);
	
	// copy and sizzle
	size_t len = 4UL * w * h;
	guchar *pRawData = g_new (guchar, len);
	size_t i, j;
	for (i = 0; i < (size_t)h; i++) for (j = 0; j < (size_t)w; j++)
	{
		size_t b1 = i * s + j * 4UL;
		size_t b2 = (i * w + j) * 4UL;
		pRawData[b2]     = data[b1 + 2];
		pRawData[b2 + 1] = data[b1 + 1];
		pRawData[b2 + 2] = data[b1];
		pRawData[b2 + 3] = data[b1 + 3];
	}
	
	GLuint ret = _create_texture_from_raw_data (pRawData, w, h, iTexture);
	
	g_free (pRawData);
	if (pWidth) *pWidth = ret ? w : 0;
	if (pHeight) *pHeight = ret ? h : 0;
	return ret;
}

GLuint cairo_dock_create_texture_from_surface_full (cairo_surface_t *pImageSurface, int *pWidth, int *pHeight)
{
	if (! g_bUseOpenGL || pImageSurface == NULL)
		return 0;
	
	return _create_texture_from_surface (pImageSurface, pWidth, pHeight, 0);
}

GLuint cairo_dock_create_texture_from_surface (cairo_surface_t *pImageSurface) {
	return cairo_dock_create_texture_from_surface_full (pImageSurface, NULL, NULL);
}

GLuint cairo_dock_create_texture_from_raw_data (const guchar *pTextureRaw, int iWidth, int iHeight)
{
	return _create_texture_from_raw_data (pTextureRaw, iWidth, iHeight, 0);
}

GLuint cairo_dock_create_texture_from_image_full (const gchar *cImageFile, double *fImageWidth, double *fImageHeight)
{
	cd_return_val_if_fail (gtk_widget_get_realized (g_pPrimaryContainer->pWidget), 0);
	double fWidth=0, fHeight=0;
	if (cImageFile == NULL)
		return 0;
	gchar *cImagePath;
	if (*cImageFile == '/')
		cImagePath = (gchar *)cImageFile;
	else
		cImagePath = cairo_dock_search_image_s_path (cImageFile);
	
	cairo_surface_t *pSurface = cairo_dock_create_surface_from_image (cImagePath,
		1.,
		0., 0.,
		CAIRO_DOCK_KEEP_RATIO,
		&fWidth,
		&fHeight,
		NULL, NULL);
	//cd_debug ("texture genere (%x, %.2fx%.2f)", pSurface, fWidth, fHeight);
	
	if (fImageWidth != NULL)
		*fImageWidth = fWidth;
	if (fImageHeight != NULL)
		*fImageHeight = fHeight;
	GLuint iTexture = cairo_dock_create_texture_from_surface (pSurface);
	cairo_surface_destroy (pSurface);
	if (cImagePath != cImageFile)
		g_free (cImagePath);
	return iTexture;
}

void cairo_dock_image_buffer_update_texture (CairoDockImageBuffer *pImage)
{
	cd_return_if_fail (pImage->pSurface != NULL);
	
	GLuint ret = _create_texture_from_surface (pImage->pSurface,
		&pImage->iTexWidth, &pImage->iTexHeight, pImage->iTexture);
	
	if (pImage->iTexture && !ret)
	{
		// clear the old, now outdated texture
		glDeleteTextures (1, &pImage->iTexture);
		pImage->iTexture = 0;
		pImage->iTexWidth = 0;
		pImage->iTexHeight = 0;
	}
	else if (!pImage->iTexture) pImage->iTexture = ret;
}

void cairo_dock_update_icon_texture (Icon *pIcon)
{
	if (pIcon != NULL) cairo_dock_image_buffer_update_texture (&pIcon->image);
}

static void _render_texture (GLuint iTexture, GLfloat mat[9], float alpha)
{
	glUseProgram (s_tex_program);
	
	glUniform1f (s_alpha_t, alpha);
	glUniform1i (s_tex_loc, 0);
	
	glUniformMatrix3fv (s_tr_t, 1, GL_FALSE, mat);
	
	glActiveTexture (GL_TEXTURE0);
	glBindTexture (GL_TEXTURE_2D, iTexture);
	glEnable (GL_BLEND);
	glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

	glBindBuffer (GL_ARRAY_BUFFER, s_vertex_buffer);
	glEnableVertexAttribArray (s_attrib_t);
	glVertexAttribPointer (s_attrib_t, 2, GL_FLOAT, GL_FALSE, 0, 0);

	glDrawArrays (GL_TRIANGLE_FAN, 0, 4);

	glDisableVertexAttribArray (s_attrib_t);
	glBindBuffer (GL_ARRAY_BUFFER, 0);
	glUseProgram (0);
}

void gldi_gl_render_texture_with_transform (GLuint iTexture, const cairo_matrix_t *tr, float alpha)
{
	GLfloat mat[] = {
		tr->xx, tr->yx, 0.0,
		tr->xy, tr->yy, 0.0,
		tr->x0, tr->y0, 1.0
	};
	_render_texture (iTexture, mat, alpha);
}

static void _calculate_transform (double x, double y, double w, double h, int vp_w, int vp_h, double rot, cairo_matrix_t *tr)
{
	cairo_matrix_init_identity (tr); // note: transformations need to be given in the "inverse" order; logically, they apply from bottom to top
	cairo_matrix_translate (tr, -1.0, -1.0); // 5. we subtract 1, so that x and y are in device coordinates (i.e. in the [-1, 1] interval)
	cairo_matrix_scale (tr, 2.0 / vp_w, 2.0 / vp_h); // 4. we normalize coordinates by the viewport size (x and y now in the [0, 2] interval)
	cairo_matrix_translate (tr, x + 0.5 * w, y + 0.5 * h); // 3. we move the rotated rectangle to its final position (coordinates are for the center point)
	cairo_matrix_rotate (tr, -rot); // 2. we rotate our rectangle as needed
	cairo_matrix_scale (tr, 0.5 * w, 0.5 * h); // 1. we scale the coordinates to get a rectangle of the correct size centered at the origin
	// 0. we start from a square with x, y \in {-1, 1} (s_vertex_coords array above)
}

void gldi_gl_render_texture (GLuint iTexture, int x, int y, int w, int h, int vp_w, int vp_h, float alpha, double rot)
{
	if (! (vp_w > 0 && vp_h > 0)) return;
	
	cairo_matrix_t tr;
	_calculate_transform (x, y, w, h, vp_w, vp_h, rot, &tr);
	gldi_gl_render_texture_with_transform (iTexture, &tr, alpha);
}

void gldi_gl_paint_texture (GLuint iTexture, gboolean bFlipY, float alpha)
{
	GLfloat mat[] = {
		1.0, 0.0, 0.0,
		0.0, bFlipY ? 1.0 : -1.0, 0.0,
		0.0, 0.0, 1.0
	};
	_render_texture (iTexture, mat, alpha);
}


void gldi_gl_draw_rectangle (int x, int y, int w, int h, int vp_w, int vp_h, int r, int lw, GldiColor *pFillColor, GldiColor *pLineColor)
{
	if (! (vp_w > 0 && vp_h > 0)) return;	
	glUseProgram (s_rect_program);
	
	glUniform4f (s_sq_r, x, y, w, h);
	glUniform2f (s_vp_r, vp_w, vp_h);
	glUniform1f (s_lw_r, lw);
	glUniform1f (s_rr_r, r);
	
	GLfloat mat[] = {
		1.0 * w / vp_w,             0.0,                        0.0,
		0.0,                        1.0 * h / vp_h,             0.0,
		(2.0 * x + w) / vp_w - 1.0, (2.0 * y + h) / vp_h - 1.0, 1.0
	};
	glUniformMatrix3fv (s_tr_r, 1, GL_FALSE, mat);
	
	glUniform4f (s_fill_color_r, pFillColor->rgba.red, pFillColor->rgba.green, pFillColor->rgba.blue, pFillColor->rgba.alpha);
	if (lw > 0) glUniform4f (s_line_color_r, pLineColor->rgba.red, pLineColor->rgba.green, pLineColor->rgba.blue, pLineColor->rgba.alpha);
	
	glEnable (GL_BLEND);
	glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	
	glBindBuffer (GL_ARRAY_BUFFER, s_vertex_buffer);
	glEnableVertexAttribArray (s_attrib_r);
	glVertexAttribPointer (s_attrib_r, 2, GL_FLOAT, GL_FALSE, 0, 0);
	
	glDrawArrays (GL_TRIANGLE_FAN, 0, 4);

	glDisableVertexAttribArray (s_attrib_r);
	glBindBuffer (GL_ARRAY_BUFFER, 0);
	glUseProgram (0);
}

void gldi_gl_get_icon_transform (const CairoIconRenderParams *pars, gboolean bFloorX, gboolean bFloorY, cairo_matrix_t *tr)
{
	cd_return_if_fail (pars->vp_w > 0 && pars->vp_h > 0);
	
	double scale = pars->scale;
	double x = (pars->x + pars->dx + (1.0 - pars->sx) * pars->w * 0.5) * scale;
	if (bFloorX) x = floor (x);
	double y = (pars->y + pars->dy + pars->h * pars->sy + (1.0 - pars->sy) * pars->h * 0.5) * scale;
	y = pars->vp_h - (bFloorY ? floor (y) : y);
	double w = pars->w * pars->sx * scale;
	if (bFloorX) w = floor (w);
	double h = pars->h * pars->sy * scale;
	if (bFloorY) h = floor (h);
	
	_calculate_transform (x, y, w, h, pars->vp_w, pars->vp_h, pars->rot_orig + pars->rot_extra, tr);
}

/**********************************************************************/

void cairo_dock_set_icon_scale (Icon *pIcon, GldiContainer *pContainer, double fZoomFactor)
{
	double fSizeX, fSizeY;
	cairo_dock_get_current_icon_size (pIcon, pContainer, &fSizeX, &fSizeY);
	glScalef (fSizeX * fZoomFactor, fSizeY * fZoomFactor, fSizeY * fZoomFactor);
}

void cairo_dock_set_container_orientation_opengl (GldiContainer *pContainer)
{
	if (pContainer->bIsHorizontal)
	{
		if (! pContainer->bDirectionUp)
		{
			glTranslatef (0., pContainer->iHeight, 0.);
			glScalef (1., -1., 1.);
		}
	}
	else
	{
		glTranslatef (pContainer->iHeight/2, pContainer->iWidth/2, 0.);
		glRotatef (-90., 0., 0., 1.);
		if (pContainer->bDirectionUp)
			glScalef (1., -1., 1.);
		glTranslatef (-pContainer->iWidth/2, -pContainer->iHeight/2, 0.);
	}
}


void cairo_dock_combine_argb_argb (void)  // taken from glitz 0.5.6
{
	glEnable(GL_BLEND);
	glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	
	glActiveTexture (GL_TEXTURE0);
	glEnable(GL_TEXTURE_2D);
	glColor4f(0., 0., 0., 1.);
	glTexEnvf (GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
	
	glActiveTexture (GL_TEXTURE1);
	glEnable(GL_TEXTURE_2D);
	glTexEnvf (GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
	
	glTexEnvf (GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
	glTexEnvf (GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_TEXTURE);
	glTexEnvf (GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_PREVIOUS);
	glTexEnvf (GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
	glTexEnvf (GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_ALPHA);
	
	glTexEnvf (GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_MODULATE);
	glTexEnvf (GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
	glTexEnvf (GL_TEXTURE_ENV, GL_SOURCE1_ALPHA, GL_PREVIOUS);
	glTexEnvf (GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
	glTexEnvf (GL_TEXTURE_ENV, GL_OPERAND1_ALPHA, GL_SRC_ALPHA);
}

void cairo_dock_draw_icon_reflect_opengl (Icon *pIcon, CairoDock *pDock)
{
	if (pDock->container.bUseReflect)
	{
		if (pDock->pRenderer->bUseStencil && g_openglConfig.bStencilBufferAvailable)
		{
			glEnable (GL_STENCIL_TEST);
			glStencilFunc (GL_EQUAL, 1, 1);
			glStencilOp (GL_KEEP, GL_KEEP, GL_KEEP);
		}
		glPushMatrix ();
		double x0, y0, x1, y1;
		double fScale = ((myIconsParam.bConstantSeparatorSize && GLDI_OBJECT_IS_SEPARATOR_ICON (pIcon)) ? 1. : pIcon->fScale);
		///double fReflectSize = MIN (myIconsParam.fReflectSize, pIcon->fHeight/pDock->container.fRatio*fScale);
		double fReflectSize = pIcon->fHeight * myIconsParam.fReflectHeightRatio * fScale;
		///double fReflectRatio = fReflectSize * pDock->container.fRatio / pIcon->fHeight / fScale  / pIcon->fHeightFactor;
		double fReflectRatio = myIconsParam.fReflectHeightRatio;
		double fOffsetY = pIcon->fHeight * fScale/2 + fReflectSize/** * pDock->container.fRatio*/ / 2 + pIcon->fDeltaYReflection;
		if (pDock->container.bIsHorizontal)
		{
			if (pDock->container.bDirectionUp)
			{
				glTranslatef (0., - fOffsetY, 0.);
				glScalef (pIcon->fWidth * pIcon->fWidthFactor * fScale, - fReflectSize/** * pDock->container.fRatio*/, 1.);  // taille du reflet et on se retourne.
				x0 = 0.;
				y0 = 1. - fReflectRatio;
				x1 = 1.;
				y1 = 1.;
			}
			else
			{
				glTranslatef (0., fOffsetY, 0.);
				glScalef (pIcon->fWidth * pIcon->fWidthFactor * fScale, fReflectSize/** * pDock->container.fRatio*/, 1.);
				x0 = 0.;
				y0 = fReflectRatio;
				x1 = 1.;
				y1 = 0.;
			}
		}
		else
		{
			if (pDock->container.bDirectionUp)
			{
				glTranslatef (fOffsetY, 0., 0.);
				glScalef (- fReflectSize/** * pDock->container.fRatio*/, pIcon->fWidth * pIcon->fWidthFactor * fScale, 1.);
				x0 = 1. - fReflectRatio;
				y0 = 0.;
				x1 = 1.;
				y1 = 1.;
			}
			else
			{
				glTranslatef (- fOffsetY, 0., 0.);
				glScalef (fReflectSize/** * pDock->container.fRatio*/, pIcon->fWidth * pIcon->fWidthFactor * fScale, 1.);
				x0 = fReflectRatio;
				y0 = 0.;
				x1 = 0.;
				y1 = 1.;
			}
		}
		
		glEnable(GL_TEXTURE_2D);
		glBindTexture(GL_TEXTURE_2D, pIcon->image.iTexture);
		glEnable(GL_BLEND);
		_cairo_dock_set_blend_alpha ();
		glTexEnvi (GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
		
		//glBlendColor(1., 1., 1., 1.);  // utile ?
		
		glPolygonMode (GL_FRONT, GL_FILL);
		glColor4f(1., 1., 1., 1.);
		
		glBegin(GL_QUADS);
		
		double fReflectAlpha = myIconsParam.fAlbedo * pIcon->fAlpha;
		if (pDock->container.bIsHorizontal)
		{
			glTexCoord2f (x0, y0);
			glColor4f (1., 1., 1., fReflectAlpha * pIcon->fReflectShading);
			glVertex3f (-.5, .5, 0.);  // Bottom Left Of The Texture and Quad
			
			glTexCoord2f (x1, y0);
			glColor4f (1., 1., 1., fReflectAlpha * pIcon->fReflectShading);
			glVertex3f (.5, .5, 0.);  // Bottom Right Of The Texture and Quad
			
			glTexCoord2f (x1, y1);
			glColor4f (1., 1., 1., fReflectAlpha);
			glVertex3f (.5, -.5, 0.);  // Top Right Of The Texture and Quad
			
			glTexCoord2f (x0, y1);
			glColor4f (1., 1., 1., fReflectAlpha);
			glVertex3f (-.5, -.5, 0.);  // Top Left Of The Texture and Quad
		}
		else
		{
			glTexCoord2f (x0, y0);
			glColor4f (1., 1., 1., fReflectAlpha * pIcon->fReflectShading);
			glVertex3f (-.5, .5, 0.);  // Bottom Left Of The Texture and Quad
			
			glTexCoord2f (x1, y0);
			glColor4f (1., 1., 1., fReflectAlpha);
			glVertex3f (.5, .5, 0.);  // Bottom Right Of The Texture and Quad
			
			glTexCoord2f (x1, y1);
			glColor4f (1., 1., 1., fReflectAlpha);
			glVertex3f (.5, -.5, 0.);  // Top Right Of The Texture and Quad
			
			glTexCoord2f (x0, y1);
			glColor4f (1., 1., 1., fReflectAlpha * pIcon->fReflectShading);
			glVertex3f (-.5, -.5, 0.);  // Top Left Of The Texture and Quad
		}
		glEnd();
		
		glPopMatrix ();
		if (pDock->pRenderer->bUseStencil && g_openglConfig.bStencilBufferAvailable)
		{
			glDisable (GL_STENCIL_TEST);
		}
	}
}

void cairo_dock_draw_icon_opengl (Icon *pIcon, G_GNUC_UNUSED CairoDock *pDock, const CairoIconRenderParams *pars)
{
	cairo_matrix_t tr;
	gldi_gl_get_icon_transform (pars, TRUE, TRUE, &tr);
	gldi_gl_render_texture_with_transform (pIcon->image.iTexture, &tr, pIcon->fAlpha);
	
	//!! TODO: reflection
	// cairo_dock_draw_icon_reflect_opengl (pIcon, pDock);
}


static inline void _compute_icon_coordinate (Icon *icon, GldiContainer *pContainer, double fDockMagnitude, double *pX, double *pY)
{
	double fX=0, fY=0;
	double fRatio = pContainer->fRatio;
	double fGlideScale;
	if (icon->fGlideOffset != 0)
	{
		double fPhase =  icon->fPhase + icon->fGlideOffset * icon->fWidth / fRatio / myIconsParam.iSinusoidWidth * G_PI;
		if (fPhase < 0)
		{
			fPhase = 0;
		}
		else if (fPhase > G_PI)
		{
			fPhase = G_PI;
		}
		fGlideScale = (1 + fDockMagnitude * myIconsParam.fAmplitude * sin (fPhase)) / icon->fScale;  // c'est un peu hacky ... il faudrait passer l'icone precedente en parametre ...
		if (! pContainer->bDirectionUp)
		{
			if (pContainer->bIsHorizontal)
				fY = (1-fGlideScale)*icon->fHeight*icon->fScale;
			else
				fX = (1-fGlideScale)*icon->fHeight*icon->fScale;
		}
	}
	else
		fGlideScale = 1;
	icon->fGlideScale = fGlideScale;
	
	if (pContainer->bIsHorizontal)
	{
		fY += pContainer->iHeight - icon->fDrawY;  // ordonnee du haut de l'icone.
		fX += icon->fDrawX + icon->fWidth * icon->fScale/2 + icon->fGlideOffset * icon->fWidth * icon->fScale * (icon->fGlideOffset < 0 ? fGlideScale : 1);  // abscisse du milieu de l'icone.
	}
	else
	{
		fY += icon->fDrawY;  // ordonnee du haut de l'icone.
		fX +=  pContainer->iWidth - (icon->fDrawX + icon->fWidth * icon->fScale/2 + icon->fGlideOffset * icon->fWidth * icon->fScale * (icon->fGlideOffset < 0 ? fGlideScale : 1));
	}
	*pX = fX;
	*pY = fY;
}

void cairo_dock_translate_on_icon_opengl (Icon *icon, GldiContainer *pContainer, double fDockMagnitude)
{
	double fX=0, fY=0;
	_compute_icon_coordinate (icon, pContainer, fDockMagnitude, &fX, &fY);
	double fMaxScale = cairo_dock_get_icon_max_scale (icon);
	
	if (pContainer->bIsHorizontal)
		glTranslatef ( (fX),  (fY - icon->fHeight * icon->fScale * (1 - icon->fGlideScale/2)), - icon->fHeight * fMaxScale);
	else
		glTranslatef ( (fY + icon->fHeight * icon->fScale * (1 - icon->fGlideScale/2)),  (fX), - icon->fHeight * fMaxScale);
}

void cairo_dock_render_hidden_dock_opengl (CairoDock *pDock)
{
	//g_print ("%s (%d, %x)\n", __func__, pDock->bIsMainDock, g_pVisibleZoneSurface);
	//\_____________________ on dessine la zone de rappel.
	_cairo_dock_set_alpha (1.0);
	if (g_pVisibleZoneBuffer.iTexture != 0)
	{
		_cairo_dock_enable_texture ();
		_cairo_dock_set_blend_over ();
		int w = MIN (myDocksParam.iZoneWidth, pDock->container.iWidth);
		int h = MIN (myDocksParam.iZoneHeight, pDock->container.iHeight);
		cd_debug ("%s (%dx%d)", __func__, w, h);
		
		if (pDock->container.bIsHorizontal)
		{
			if (pDock->container.bDirectionUp)
				glTranslatef ((pDock->container.iWidth)/2, h/2, 0.);
			else
				glTranslatef ((pDock->container.iWidth)/2, pDock->container.iHeight - h/2, 0.);
		}
		else
		{
			if (!pDock->container.bDirectionUp)
				glTranslatef (h/2, (pDock->container.iWidth)/2, 0.);
			else
				glTranslatef (pDock->container.iHeight - h/2, (pDock->container.iWidth)/2, 0.);
		}
		
		if (! pDock->container.bIsHorizontal)
			glRotatef (90., 0, 0, 1);
		if (! pDock->container.bDirectionUp)  // reverse image with dock.
			glScalef (1., -1., 1.);
		
		_cairo_dock_apply_texture_at_size (g_pVisibleZoneBuffer.iTexture, w, h);
		
		_cairo_dock_disable_texture ();
	}
	
	//\_____________________ on dessine les icones demandant l'attention.
	GList *pFirstDrawnElement = cairo_dock_get_first_drawn_element_linear (pDock->icons);
	if (pFirstDrawnElement == NULL)
		return;
	double fDockMagnitude = cairo_dock_calculate_magnitude (pDock->iMagnitudeIndex);
	
	double y;
	Icon *icon;
	GList *ic = pFirstDrawnElement;
	GldiColor *pHiddenBgColor;
	GldiColor bg_color;
	const double r = 4; // corner radius of the background
	const double gap = 2;  // gap to the screen
	double dw = (myIconsParam.iIconGap > 2 ? 2 : 0);  // 1px margin around the icons for a better readability (only if icons won't be stuck together then).
	double w, h;
	_cairo_dock_set_blend_alpha ();
	do
	{
		icon = ic->data;
		if (icon->bIsDemandingAttention || icon->bAlwaysVisible)
		{
			//g_print ("%s : %d (%d)\n", icon->cName, icon->bIsDemandingAttention, icon->Xid);
			y = icon->fDrawY;
			icon->fDrawY = (pDock->container.bDirectionUp ? pDock->container.iHeight - icon->fHeight * icon->fScale - gap : gap);
			
			if (icon->bHasHiddenBg)
			{
				/// TODO: handle default style bg ...
				
				if (icon->pHiddenBgColor)  // custom bg color
					pHiddenBgColor = icon->pHiddenBgColor;
				else if (! myDocksParam.bUseDefaultColors)  // default bg color
					pHiddenBgColor = &myDocksParam.fHiddenBg;
				else
				{
					gldi_style_color_get (GLDI_COLOR_BG, &bg_color);
					pHiddenBgColor = &bg_color;
				}
				//if (pHiddenBgColor[3] != 0)
				{
					_cairo_dock_set_blend_alpha ();
					glColor4f (pHiddenBgColor->rgba.red, pHiddenBgColor->rgba.green, pHiddenBgColor->rgba.blue, pHiddenBgColor->rgba.alpha * pDock->fPostHideOffset);
					
					glPushMatrix ();
					w = icon->fWidth * icon->fScale;
					h = icon->fHeight * icon->fScale;
					if (pDock->container.bIsHorizontal)
					{
						glTranslatef (icon->fDrawX + w/2,
							pDock->container.iHeight - icon->fDrawY - h/2,
							0.);
						cairo_dock_draw_rounded_rectangle_opengl (w - 2*r + dw, h, r, 0, NULL);
					}
					else
					{
						glTranslatef (icon->fDrawY + h/2,
							pDock->container.iWidth - icon->fDrawX - w/2,
							0.);
						cairo_dock_draw_rounded_rectangle_opengl (h - 2*r + dw, w, r, 0, NULL);
					}
					glPopMatrix ();
				}
			}
			
			glPushMatrix ();
			icon->fAlpha = pDock->fPostHideOffset * pDock->fPostHideOffset;
			cairo_dock_render_one_icon (icon, pDock, NULL, fDockMagnitude, TRUE);
			glPopMatrix ();
			icon->fDrawY = y;
		}
		ic = cairo_dock_get_next_element (ic, pDock->icons);
	} while (ic != pFirstDrawnElement);
}




void cairo_dock_draw_texture_with_alpha (GLuint iTexture, int iWidth, int iHeight, double fAlpha)
{
	_cairo_dock_enable_texture ();
	//~ if (fAlpha == 1)
		//~ _cairo_dock_set_blend_over ();
	//~ else
		///_cairo_dock_set_blend_alpha ();
	_cairo_dock_set_blend_over ();  // gives the best result, at least with fAlpha=1
	
	_cairo_dock_apply_texture_at_size_with_alpha (iTexture, iWidth, iHeight, fAlpha);
	
	_cairo_dock_disable_texture ();
}

void cairo_dock_draw_texture (GLuint iTexture, int iWidth, int iHeight)
{
	cairo_dock_draw_texture_with_alpha (iTexture, iWidth, iHeight, 1.);
}

void cairo_dock_apply_icon_texture_at_current_size (Icon *pIcon, GldiContainer *pContainer)
{
	double fSizeX, fSizeY;
	cairo_dock_get_current_icon_size (pIcon, pContainer, &fSizeX, &fSizeY);
	
	_cairo_dock_apply_texture_at_size (pIcon->image.iTexture, fSizeX, fSizeY);
}

void cairo_dock_draw_icon_texture (Icon *pIcon, GldiContainer *pContainer)
{
	double fSizeX, fSizeY;
	cairo_dock_get_current_icon_size (pIcon, pContainer, &fSizeX, &fSizeY);
	
	cairo_dock_draw_texture_with_alpha (pIcon->image.iTexture,
		fSizeX,
		fSizeY,
		pIcon->fAlpha);
}

static inline void _draw_icon_bent_backwards (Icon *pIcon, GldiContainer *pContainer, double f)
{
	GLuint iOriginalTexture = pIcon->original_image.iTexture;
	cd_return_if_fail (iOriginalTexture != 0);
	
	gldi_gl_container_set_perspective_view_for_icon (pIcon);
	
	int iWidth, iHeight;
	cairo_dock_get_icon_extent (pIcon, &iWidth, &iHeight);
	glScalef (1., -1., 1.);
	glTranslatef (0., -iHeight/2, 0.);  // rotation de 50° sur l'axe des X a la base de l'icone.
	glRotatef (-50.*f, 1., 0., 0.);
	glTranslatef (0., iHeight/2, 0.);
	
	_cairo_dock_enable_texture ();
	_cairo_dock_set_blend_source ();
	glBindTexture (GL_TEXTURE_2D, iOriginalTexture);
	double a=.25, b=.1;
	//double a=.0, b=.0;
	_cairo_dock_apply_current_texture_at_size_with_offset (iWidth*(1+b*f),
		iHeight*(1+a*f),
		0.,
		iHeight*(a/2*f));  // on elargit un peu la texture, car avec l'effet de profondeur elle parait trop petite.
	_cairo_dock_disable_texture ();
	
	gldi_gl_container_set_ortho_view (pContainer);
}
static gboolean _transition_step (Icon *pIcon, gpointer data)
{
	CairoDock *pDock = gldi_dock_get (pIcon->cParentDockName);
	if (pDock == NULL)
		return FALSE;
	
	double f = cairo_dock_get_transition_fraction (pIcon);
	if (!pIcon->pAppli->bIsHidden)
		f = 1 - f;
	
	_draw_icon_bent_backwards (pIcon, CAIRO_CONTAINER (pDock), f);
	return TRUE;
}
static void _maybe_reset_icon_image (gpointer data)
{
	Icon *pIcon = (Icon*)data;
	if (! pIcon->pAppli->bIsHidden)
	{
		cd_return_if_fail (pIcon->original_image.pSurface != NULL);
		
		cairo_dock_unload_image_buffer (&pIcon->image);
		pIcon->image = pIcon->original_image;
		memset (&pIcon->original_image, 0, sizeof (CairoDockImageBuffer));
		cairo_dock_redraw_icon (pIcon);
	}
}
void cairo_dock_draw_hidden_appli_icon (Icon *pIcon, GldiContainer *pContainer, gboolean bStateChanged)
{
	if (!pIcon->original_image.pSurface)
	{
		// save the original icon image
		pIcon->original_image = pIcon->image;
		memset (&pIcon->image, 0, sizeof (CairoDockImageBuffer));
		
		// create a new blank image
		cairo_surface_t *pSurface = cairo_dock_create_blank_surface (pIcon->original_image.iWidth, pIcon->original_image.iHeight);
		cairo_dock_load_image_buffer_from_surface (&pIcon->image, pSurface, pIcon->original_image.iWidth, pIcon->original_image.iHeight);
	}
	
	if (bStateChanged)
	{
		cairo_dock_remove_transition_on_icon (pIcon);
		
		cairo_dock_set_transition_on_icon (pIcon, pContainer,
			(CairoDockTransitionRenderFunc) NULL,
			(CairoDockTransitionGLRenderFunc) _transition_step,
			TRUE,  // slow
			500,  // ms
			TRUE,  // remove when finished
			pIcon,
			_maybe_reset_icon_image);
	}
	else if (pIcon->pAppli->bIsHidden)
	{
		if (!cairo_dock_begin_draw_icon (pIcon, 0))
			return ;
		_draw_icon_bent_backwards (pIcon, pContainer, 1.);
		cairo_dock_end_draw_icon (pIcon);
	}
	else cd_warning ("Called for non-hidden appli!");
}
