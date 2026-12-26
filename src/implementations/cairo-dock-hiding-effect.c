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

#include "cairo-dock-animations.h"  // definition of CairoDockHidingEffect
#include "cairo-dock-log.h"
#include "cairo-dock-draw-opengl.h"
#include "cairo-dock-opengl-priv.h"
#include "cairo-dock-backends-manager.h"
#include "cairo-dock-hiding-effect.h"
#include "cairo-dock-dock-priv.h"

extern gboolean g_bUseOpenGL;
extern CairoDockGLConfig g_openglConfig;

static void _init_opengl (CairoDock *pDock)
{
	if (g_bUseOpenGL)
	{
		gldi_gl_offscreen_context_make_current ();
		cairo_dock_create_redirect_texture_for_dock (pDock);
	}
}

static void _pre_render_opengl (CairoDock *pDock, G_GNUC_UNUSED double fOffset)
{
	if (pDock->iFboId == 0 || pDock->iRedirectedTexture == 0) cairo_dock_create_redirect_texture_for_dock (pDock);
	cd_return_if_fail (pDock->iFboId != 0);
	
	// on attache la texture au FBO.
	glBindFramebuffer (GL_FRAMEBUFFER, pDock->iFboId);  // on redirige sur notre FBO.
	glFramebufferTexture2D (GL_FRAMEBUFFER,
		GL_COLOR_ATTACHMENT0,
		GL_TEXTURE_2D,
		pDock->iRedirectedTexture,
		0);  // attach the texture to FBO color attachment point.
	
	GLenum status = glCheckFramebufferStatus (GL_FRAMEBUFFER);
	if (status != GL_FRAMEBUFFER_COMPLETE)
	{
		cd_warning ("FBO not ready");
		return;
	}
	glClear (GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); //!! TODO: no depth buffer?
}

  ///////////////
 // MOVE DOWN //
///////////////

static GLuint s_move_down_program = 0;
static GLuint s_move_down_t = 0;
static GLuint s_move_down_aa = 0;
static GLuint s_move_down_tr = 0;
static GLuint s_move_down_vb = 0;
static GLuint s_move_down_pos = 0;
static GLuint s_move_down_tex = 0;

#define NB_POINTS 11  // 5 carres de part et d'autre.

static gboolean _compile_move_down_program (void)
{
	cd_return_val_if_fail (s_move_down_program == 0, TRUE);
	
	cd_return_val_if_fail (gldi_gl_offscreen_context_make_current (), FALSE);
	
	s_move_down_program = gldi_gl_create_program_from_files (GLDI_SHARE_DATA_DIR"/shaders/move_down_vert.glsl", GLDI_SHARE_DATA_DIR"/shaders/base_frag.glsl");
	if (!s_move_down_program) return FALSE; // warning already shown
	
	s_move_down_t   = glGetUniformLocation (s_move_down_program, "t");
	s_move_down_tex = glGetUniformLocation (s_move_down_program, "tex");
	s_move_down_aa  = glGetUniformLocation (s_move_down_program, "aa");
	s_move_down_tr  = glGetUniformLocation (s_move_down_program, "tr");
	s_move_down_pos = glGetAttribLocation  (s_move_down_program, "position");
	
	GLfloat vertex_coords[4 * (NB_POINTS + 1)];
	int i;
	for (i = 0; i <= NB_POINTS; i++)
	{
		vertex_coords[4*i    ] = (2.0 * i) / NB_POINTS - 1.0;
		vertex_coords[4*i + 1] = 1.0;
		vertex_coords[4*i + 2] = (2.0 * i) / NB_POINTS - 1.0;
		vertex_coords[4*i + 3] = -1.0;
	}
	
	glGenBuffers (1, &s_move_down_vb);
	glBindBuffer (GL_ARRAY_BUFFER, s_move_down_vb);
	glBufferData (GL_ARRAY_BUFFER, sizeof (vertex_coords), vertex_coords, GL_STATIC_DRAW);
	glBindBuffer (GL_ARRAY_BUFFER, 0);
	
	return TRUE;
}

static inline double _compute_y_offset (CairoDock *pDock, double fOffset)
{
	int N = (pDock->bIsHiding ? myBackendsParam.iHideNbSteps : myBackendsParam.iUnhideNbSteps);
	int k = (1 - fOffset) * N;
	double a = pow (1./pDock->iMaxDockHeight, 1./N);  // le dernier step est un ecart d'environ 1 pixel.
	return pDock->iMaxDockHeight * pow (a, k) * (pDock->container.bDirectionUp ? 1 : -1);
}

static void _pre_render_move_down (CairoDock *pDock, double fOffset, cairo_t *pCairoContext)
{
	double dy = _compute_y_offset (pDock, fOffset);
	if (pDock->container.bIsHorizontal)
		cairo_translate (pCairoContext, 0., dy);
	else
		cairo_translate (pCairoContext, dy, 0.);
}

static void _post_render_move_down_opengl (CairoDock *pDock, double fOffset)
{
	if (pDock->iFboId == 0) return; // warning already shown in pre-render function
	
	cd_return_if_fail (pDock->container.pGLArea != NULL);
	gtk_gl_area_attach_buffers (GTK_GL_AREA (pDock->container.pGLArea));
	
	glUseProgram (s_move_down_program);
	glUniform1f (s_move_down_t, fOffset);
	glUniform1f (s_move_down_aa, 1.0); // alpha -- always fully opaque
	
	GLfloat tr[4];
	if (pDock->container.bIsHorizontal)
	{
		tr[0] = 1.0; tr[1] = 0.0; tr[2] = 0.0;
		if (pDock->container.bDirectionUp) tr[3] = 1.0;
		else tr[3] = -1.0;
	}
	else
	{
		tr[0] = 0.0; tr[3] = 0.0;
		if (pDock->container.bDirectionUp) { tr[1] = 1.0; tr[2] = -1.0; }
		else { tr[1] = -1.0; tr[2] = 1.0; }
	}
	glUniformMatrix2fv (s_move_down_tr, 1, GL_FALSE, tr);
	
	glUniform1i (s_move_down_tex, 0);
	glActiveTexture (GL_TEXTURE0);
	glBindTexture (GL_TEXTURE_2D, pDock->iRedirectedTexture);
	glEnable (GL_BLEND);
	glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	
	glBindBuffer (GL_ARRAY_BUFFER, s_move_down_vb);
	glEnableVertexAttribArray (s_move_down_pos);
	glVertexAttribPointer (s_move_down_pos, 2, GL_FLOAT, GL_FALSE, 0, 0);

	glDrawArrays (GL_TRIANGLE_STRIP, 0, 2 * (NB_POINTS + 1));

	glDisableVertexAttribArray (s_move_down_pos);
	glBindBuffer (GL_ARRAY_BUFFER, 0);
	glUseProgram (0);
}


  //////////////
 // FADE OUT //
//////////////

static void _post_render_fade_out (CairoDock *pDock, double fOffset, cairo_t *pCairoContext)
{
	double fAlpha = 1 - fOffset;
	cairo_rectangle (pCairoContext,
		0,
		0,
		pDock->container.bIsHorizontal ? pDock->container.iWidth : pDock->container.iHeight, pDock->container.bIsHorizontal ? pDock->container.iHeight : pDock->container.iWidth);
	cairo_set_line_width (pCairoContext, 0);
	cairo_set_operator (pCairoContext, CAIRO_OPERATOR_DEST_OUT);
	cairo_set_source_rgba (pCairoContext, 0.0, 0.0, 0.0, 1. - fAlpha);
	cairo_fill (pCairoContext);
}

static void _post_render_fade_out_opengl (CairoDock *pDock, double fOffset)
{
	if (pDock->iFboId == 0) return; // warning already shown in pre-render function
	
	cd_return_if_fail (pDock->container.pGLArea != NULL);
	gtk_gl_area_attach_buffers (GTK_GL_AREA (pDock->container.pGLArea));
	
	double fAlpha = 1 - fOffset;
	gldi_gl_paint_texture (pDock->iRedirectedTexture, FALSE, fAlpha);
}

  //////////////////////
 // SEMI TRANSPARENT //
//////////////////////

#define CD_SEMI_ALPHA .33
static void _post_render_semi_transparent (CairoDock *pDock, double fOffset, cairo_t *pCairoContext)
{
	double fAlpha = (1 - CD_SEMI_ALPHA)*fOffset;
	cairo_rectangle (pCairoContext,
		0,
		0,
		pDock->container.bIsHorizontal ? pDock->container.iWidth : pDock->container.iHeight, pDock->container.bIsHorizontal ? pDock->container.iHeight : pDock->container.iWidth);
	cairo_set_line_width (pCairoContext, 0);
	cairo_set_operator (pCairoContext, CAIRO_OPERATOR_DEST_OUT);
	cairo_set_source_rgba (pCairoContext, 0.0, 0.0, 0.0, fAlpha);
	cairo_fill (pCairoContext);
}

static void _post_render_semi_transparent_opengl (CairoDock *pDock, double fOffset)
{
	double fAlpha = 1 - (1 - CD_SEMI_ALPHA)*fOffset;
	_post_render_fade_out_opengl (pDock, 1.0 - fAlpha);
}

  //////////////
 // ZOOM OUT //
//////////////

static inline double _compute_zoom (CairoDock *pDock, double fOffset)
{
	int N = (pDock->bIsHiding ? myBackendsParam.iHideNbSteps : myBackendsParam.iUnhideNbSteps);
	int k = fOffset * N;
	double a = pow (1./pDock->iMaxDockHeight, 1./N);  // le premier step est un ecart d'environ 1 pixels.
	return 1 - pow (a, N - k);
}

static void _pre_render_zoom (CairoDock *pDock, double fOffset, cairo_t *pCairoContext)
{
	double z = _compute_zoom (pDock, fOffset);
	int iWidth, iHeight;
	iWidth = pDock->container.iWidth;
	iHeight = pDock->container.iHeight;
	
	if (pDock->container.bIsHorizontal)
	{
		if (pDock->container.bDirectionUp)
		{
			cairo_translate (pCairoContext, iWidth/2, iHeight);
			cairo_scale (pCairoContext, z, z);
			cairo_translate (pCairoContext, -iWidth/2, -iHeight);
		}
		else
		{
			cairo_translate (pCairoContext, iWidth/2, 0.);
			cairo_scale (pCairoContext, z, z);
			cairo_translate (pCairoContext, -iWidth/2, 0.);
		}
	}
	else
	{
		if (pDock->container.bDirectionUp)
		{
			cairo_translate (pCairoContext, iHeight, iWidth/2);
			cairo_scale (pCairoContext, z, z);
			cairo_translate (pCairoContext, -iHeight, -iWidth/2);
		}
		else
		{
			cairo_translate (pCairoContext, 0., iWidth/2);
			cairo_scale (pCairoContext, z, z);
			cairo_translate (pCairoContext, 0., -iWidth/2);
		}
	}
}

static void _post_render_zoom_opengl (CairoDock *pDock, double fOffset)
{
	if (pDock->iFboId == 0) return; // warning already shown in pre-render function
	
	cd_return_if_fail (pDock->container.pGLArea != NULL);
	gtk_gl_area_attach_buffers (GTK_GL_AREA (pDock->container.pGLArea));
	
	double z = _compute_zoom (pDock, fOffset);
	
	cairo_matrix_t mat = {0};
	mat.xx = z;
	mat.yy = -z;
	
	if (pDock->container.bIsHorizontal)
	{
		if (pDock->container.bDirectionUp) mat.y0 = z - 1.0;
		else mat.y0 = 1.0 - z;
	}
	else
	{
		if (pDock->container.bDirectionUp) mat.x0 = 1.0 - z;
		else mat.x0 = z - 1.0;
	}
	
	gldi_gl_render_texture_with_transform (pDock->iRedirectedTexture, &mat, 1.0);
}

  /////////////
 // FOLDING //
/////////////

static GLuint s_folding_program = 0;
static GLuint s_folding_t = 0;
static GLuint s_folding_aa = 0;
static GLuint s_folding_tr = 0;
static GLuint s_folding_vb = 0;
static GLuint s_folding_pos = 0;
static GLuint s_folding_tex = 0;

#define NB_POINTS2 20  // 20 points de pliage.
static gboolean _compile_folding_program (void)
{
	cd_return_val_if_fail (s_folding_program == 0, TRUE);
	
	cd_return_val_if_fail (gldi_gl_offscreen_context_make_current (), FALSE);
	
	s_folding_program = gldi_gl_create_program_from_files (GLDI_SHARE_DATA_DIR"/shaders/folding_vert.glsl", GLDI_SHARE_DATA_DIR"/shaders/base_frag.glsl");
	if (!s_folding_program) return FALSE; // warning already shown
	
	s_folding_t   = glGetUniformLocation (s_folding_program, "t");
	s_folding_tex = glGetUniformLocation (s_folding_program, "tex");
	s_folding_aa  = glGetUniformLocation (s_folding_program, "aa");
	s_folding_tr  = glGetUniformLocation (s_folding_program, "tr");
	s_folding_pos = glGetAttribLocation  (s_folding_program, "position");
	
	GLfloat vertex_coords[6 * (NB_POINTS2 + 1)];
	int i;
	for (i = 0; i <= NB_POINTS2; i++)
	{
		vertex_coords[6*i    ] = (2.0 * i) / NB_POINTS2 - 1.0;
		vertex_coords[6*i + 1] = 1.0;
		vertex_coords[6*i + 2] = i&1;
		vertex_coords[6*i + 3] = (2.0 * i) / NB_POINTS2 - 1.0;
		vertex_coords[6*i + 4] = -1.0;
		vertex_coords[6*i + 5] = i&1;
	}
	
	glGenBuffers (1, &s_folding_vb);
	glBindBuffer (GL_ARRAY_BUFFER, s_folding_vb);
	glBufferData (GL_ARRAY_BUFFER, sizeof (vertex_coords), vertex_coords, GL_STATIC_DRAW);
	glBindBuffer (GL_ARRAY_BUFFER, 0);
	
	return TRUE;
}

static void _pre_render_folding (CairoDock *pDock, double fOffset, cairo_t *pCairoContext)
{
	double z = (1 - fOffset) * (1 - fOffset);
	int iWidth, iHeight;
	if (pDock->container.bIsHorizontal)
	{
		iWidth = pDock->container.iWidth;
		iHeight = pDock->container.iHeight;
		cairo_translate (pCairoContext, iWidth/2, 0.);
		cairo_scale (pCairoContext, z, 1.);
		cairo_translate (pCairoContext, -iWidth/2, -0.);
	}
	else
	{
		iWidth = pDock->container.iHeight;
		iHeight = pDock->container.iWidth;
		cairo_translate (pCairoContext, 0., iHeight/2);
		cairo_scale (pCairoContext, 1., z);
		cairo_translate (pCairoContext, -0., -iHeight/2);
	}
}

static void _post_render_folding_opengl (CairoDock *pDock, double fOffset)
{
	if (pDock->iFboId == 0) return; // warning already shown in pre-render function
	
	cd_return_if_fail (pDock->container.pGLArea != NULL);
	gtk_gl_area_attach_buffers (GTK_GL_AREA (pDock->container.pGLArea));
	
	glUseProgram (s_folding_program);
	glUniform1f (s_folding_t, fOffset);
	glUniform1f (s_folding_aa, 1.0); // alpha -- always fully opaque
	
	GLfloat tr[4];
	if (pDock->container.bIsHorizontal)
	{
		tr[0] = 1.0; tr[1] = 0.0; tr[2] = 0.0;
		if (pDock->container.bDirectionUp) tr[3] = 1.0;
		else tr[3] = -1.0;
	}
	else
	{
		tr[0] = 0.0; tr[3] = 0.0;
		if (pDock->container.bDirectionUp) { tr[1] = 1.0; tr[2] = -1.0; }
		else { tr[1] = -1.0; tr[2] = 1.0; }
	}
	glUniformMatrix2fv (s_folding_tr, 1, GL_FALSE, tr);
	
	glUniform1i (s_folding_tex, 0);
	glActiveTexture (GL_TEXTURE0);
	glBindTexture (GL_TEXTURE_2D, pDock->iRedirectedTexture);
	glEnable (GL_BLEND);
	glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glEnable (GL_DEPTH_TEST);
	
	glBindBuffer (GL_ARRAY_BUFFER, s_folding_vb);
	glEnableVertexAttribArray (s_folding_pos);
	glVertexAttribPointer (s_folding_pos, 3, GL_FLOAT, GL_FALSE, 0, 0);

	glDrawArrays (GL_TRIANGLE_STRIP, 0, 2 * (NB_POINTS2 + 1));

	glDisable (GL_DEPTH_TEST);
	glDisableVertexAttribArray (s_folding_pos);
	glBindBuffer (GL_ARRAY_BUFFER, 0);
	glUseProgram (0);
}

void cairo_dock_register_hiding_effects (void)
{
	CairoDockHidingEffect *p;
	p = g_new0 (CairoDockHidingEffect, 1);
	p->cDisplayedName = _("Move down");
	p->pre_render = _pre_render_move_down;
	if (g_bUseOpenGL && _compile_move_down_program ())
	{
		p->init = _init_opengl;
		p->pre_render_opengl = _pre_render_opengl;
		p->post_render_opengl = _post_render_move_down_opengl;
	}
	cairo_dock_register_hiding_effect ("Move down", p);
	
	p = g_new0 (CairoDockHidingEffect, 1);
	p->cDisplayedName = _("Fade out");
	p->init = _init_opengl;
	p->pre_render_opengl = _pre_render_opengl;
	p->post_render = _post_render_fade_out;
	p->post_render_opengl = _post_render_fade_out_opengl;
	cairo_dock_register_hiding_effect ("Fade out", p);
	
	p = g_new0 (CairoDockHidingEffect, 1);
	p->cDisplayedName = _("Semi transparent");
	p->init = _init_opengl;
	p->pre_render_opengl = _pre_render_opengl;
	p->post_render = _post_render_semi_transparent;
	p->post_render_opengl = _post_render_semi_transparent_opengl;
	p->bCanDisplayHiddenDock = TRUE;
	cairo_dock_register_hiding_effect ("Semi transparent", p);
	
	p = g_new0 (CairoDockHidingEffect, 1);
	p->cDisplayedName = _("Zoom out");
	p->init = _init_opengl;
	p->pre_render = _pre_render_zoom;
	p->pre_render_opengl = _pre_render_opengl;
	p->post_render_opengl = _post_render_zoom_opengl;
	cairo_dock_register_hiding_effect ("Zoom out", p);
	
	p = g_new0 (CairoDockHidingEffect, 1);
	p->cDisplayedName = _("Folding");
	p->pre_render = _pre_render_folding;
	if (g_bUseOpenGL && _compile_folding_program ())
	{
		p->init = _init_opengl;
		p->pre_render_opengl = _pre_render_opengl;
		p->post_render_opengl = _post_render_folding_opengl;
	}
	cairo_dock_register_hiding_effect ("Folding", p);
}
