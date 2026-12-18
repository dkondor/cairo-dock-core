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

#ifndef __CAIRO_DOCK_ICON_MANAGER__
#define  __CAIRO_DOCK_ICON_MANAGER__

#include <glib.h>

#include "cairo-dock-struct.h"
#include "cairo-dock-object.h"
#include "cairo-dock-style-facility.h"  // GldiTextDescription
#include "cairo-dock-icon-factory.h"  // CairoDockIconGroup
G_BEGIN_DECLS

/**
*@file cairo-dock-icon-manager.h This class manages the icons parameters and their associated resources.
*
* Specialized Icons are handled by the corresponding manager.
*/

// manager
typedef struct _CairoIconsParam CairoIconsParam;

#ifndef _MANAGER_DEF_
extern CairoIconsParam myIconsParam;
extern GldiObjectManager myIconObjectMgr;
#endif

#define CAIRO_DOCK_DEFAULT_ICON_SIZE 128

// params
typedef enum {
	CAIRO_DOCK_NORMAL_SEPARATOR,
	CAIRO_DOCK_FLAT_SEPARATOR,
	CAIRO_DOCK_PHYSICAL_SEPARATOR,
	CAIRO_DOCK_NB_SEPARATOR_TYPES
	} CairoDockSeparatorType;

struct _CairoIconsParam {
	// icons
	CairoDockIconGroup tIconTypeOrder[CAIRO_DOCK_NB_GROUPS];
	gdouble fReflectHeightRatio;
	gdouble fAlbedo;
	gdouble fAmplitude;
	gint iSinusoidWidth;
	gint iIconGap;
	gint iStringLineWidth;
	gdouble fStringColor[4];
	gdouble fAlphaAtRest;
	///gdouble fReflectSize;
	gchar *cIconTheme;
	gchar *cBackgroundImagePath;
	gint iIconWidth;  // default icon size
	gint iIconHeight;
	// separators
	CairoDockSeparatorType iSeparatorType;
	gint iSeparatorWidth;
	gint iSeparatorHeight;
	gchar *cSeparatorImage;
	gboolean bRevolveSeparator;
	gboolean bConstantSeparatorSize;
	gboolean bSeparatorUseDefaultColors;
	GldiColor fSeparatorColor;
	// labels
	GldiTextDescription iconTextDescription;
	GldiTextDescription quickInfoTextDescription;
	gboolean bLabelForPointedIconOnly;
	gint iLabelSize;  // taille des etiquettes des icones, en prenant en compte le contour et la marge.
	gdouble fLabelAlphaThreshold;
	gdouble fExtraScale;
	};


/**
 * Helper structure to collect the 2D rendering parameters for an icon.
 * Positioning and size information is propagated here, no additional state tracking is used.
 * 
 * Rendering takes place in the following steps:
 * 1. cairo_dock_render_one_icon () is called (with pCairoContext == NULL in the case of OpenGL).
 * 2. This function calculates the base position of and icon and fills out x, y, w, h, rot_orig; this includes:
 *   - the icon's position as set by the dock renderer
 *   - zoom effect applied
 *   - folding / unfolding effect applied
 *   - glide effect applied
 * 3. It applies any additional scaling to sx and sy ("Extra icon scale" parameter), sets all other members to zero
 * 4. It sets vp_w and vp_h based on the size of the dock's container (TODO: is there a case when we're not rendering to the dock directly?)
 * 5. NOTIFICATION_PRE_RENDER_ICON is emitted; this is used by subscribers to:
 *   5.1. Adjust parameters (dx, dy, sx, sy and rot_extra) for simple effects -- connect with GLDI_RUN_FIRST
 *   5.2. Render any background -- connect with GLDI_RUN_AFTER; depending on the type of background effect,
 *        these can be rendered in the original box (x, y, w, h and rot_orig), or with taking into account the additional transformations
 * 6. NOTIFICATION_RENDER_ICON is emitted; this is used by subscribers to:
 *   6.1. Actually render the icon -- connect with GLDI_RUN_FIRST. This should be done only once (use the bHasBeenRendered parameter).
 *        If no plugin takes over the rendering, it will be done by the core by simply copying the icon's surface with the transformations applied.
 *   6.2. Render any overlays -- connect with GLDI_RUN_AFTER, so these go above the icon.
 * 7. Additional, core overlays are drawn with cairo_dock_draw_icon_overlays_cairo() / cairo_dock_draw_icon_overlays_opengl()
 *    TODO: move this to be part of the NOTIFICATION_RENDER_ICON notification?
 * 8. The icon's label is rendered in the standard position (above or next to the icon) if necessary
 *    (if visible and if not done by the dock renderer).
 * 
 * Note: transparency is not currently tracked; renderers should just take into account icon->fAlpha directly.
 */
struct _CairoIconRenderParams {
	/// lower left corner coordinates, in logical pixels, real orientation
	double x, y;
	/// size of the box allocated for the icon, in logical pixels
	double w, h;
	/// rotation in the x-y plane, in radians
	double rot_orig;
	/// additional offset to apply (in logical pixels)
	double dx, dy;
	/// additional scaling to apply (relative)
	double sx, sy;
	/// additional rotation in the x-y plane, in radians
	double rot_extra;
	/// size of the viewport in which rendering takes place (needed for OpenGL), in device ("real") pixels
	int vp_w, vp_h;
	/// scale factor of the rendering target (to convert between logical and device pixels)
	int scale;
};

/// signals
typedef enum {
	/// notification called when an icon's sub-dock is starting to (un)fold. data : {Icon}
	NOTIFICATION_UNFOLD_SUBDOCK = NB_NOTIFICATIONS_OBJECT,
	/// notification called when an icon is updated in the fast rendering loop.
	NOTIFICATION_UPDATE_ICON,
	/// notification called when an icon is updated in the slow rendering loop.
	NOTIFICATION_UPDATE_ICON_SLOW,
	/// notification called when the background of an icon is rendered.
	NOTIFICATION_PRE_RENDER_ICON,
	/// notification called when an icon is rendered.
	NOTIFICATION_RENDER_ICON,
	/// notification called when an icon is stopped, for instance before it is removed.
	NOTIFICATION_STOP_ICON,
	/// notification called when someone asks for an animation for a given icon.
	NOTIFICATION_REQUEST_ICON_ANIMATION,
	/// 
	NB_NOTIFICATIONS_ICON
	} CairoIconNotifications;



/** Execute an action on all icons.
*@param pFunction the action.
*@param pUserData data passed to the callback.
*/
void gldi_icons_foreach (GldiIconFunc pFunction, gpointer pUserData);


void cairo_dock_hide_show_launchers_on_other_desktops (void);

void cairo_dock_set_specified_desktop_for_icon (Icon *pIcon, int iSpecificDesktop);

/** Search the icon size of a GtkIconSize.
 * @param iIconSize a GtkIconSize
 * @return the maximum between the width and the height of the icon size in pixel (or 128 if there is a problem) 
 */
gint cairo_dock_search_icon_size (GtkIconSize iIconSize);

/** Search the path of an icon into the defined icons themes. It also handles the '~' character in paths.
 * @param cFileName name of the icon file.
 * @param iDesiredIconSize desired icon size if we use icons from user icons theme.
 * @return the complete path of the icon, or NULL if not found.
 */
gchar *cairo_dock_search_icon_s_path (const gchar *cFileName, gint iDesiredIconSize);

void cairo_dock_add_path_to_icon_theme (const gchar *cPath);

void cairo_dock_remove_path_from_icon_theme (const gchar *cPath);


void gldi_register_icons_manager (void);

G_END_DECLS
#endif
