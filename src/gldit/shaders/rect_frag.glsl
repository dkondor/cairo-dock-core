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

precision highp float;
uniform vec4 square;
uniform float border;
uniform float r;
uniform vec4 fill_color;
uniform vec4 line_color;

void main() {
	vec2 c1 = gl_FragCoord.xy - square.xy;
	float aa = 1.0;
	vec4 color = fill_color;
	if (
		(c1.x < r || c1.x > square.z - r) && 
		(c1.y < r || c1.y > square.w - r) 
	)
	{
		float x1 = (c1.x < r) ? r : square.z - r;
		float y1 = (c1.y < r) ? r : square.w - r;
		float d = distance (vec2(x1, y1), c1);
		if (d > r + 0.5) discard;
		if (d > r - 0.5) aa = r + 0.5 - d;
		if (border > 0.0)
		{
			if (d > r - border + 0.5)
			{
				color = line_color;
				color.a *= aa;
			}
			else if (d > r - border - 0.5) {
				float tmp = d - r + border + 0.5;
				/* mix non-premultiplied colors, leave premultiplied alpha */
				color.a = fill_color.a * (1.0 - line_color.a * tmp) + line_color.a * tmp;
				color.rgb = (fill_color.rgb * fill_color.a * (1.0 - line_color.a * tmp) + line_color.rgb * line_color.a * tmp);
				gl_FragColor = color;
				return;
			}
		}
		else color.a *= aa;
	}
	else if (c1.x < border || c1.x > square.z - border || c1.y < border || c1.y > square.w - border)
	{
		color = line_color;
	}
	gl_FragColor = vec4(color.rgb * color.a, color.a); // premultiply alpha
}

