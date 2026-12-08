/* Copyright © 2013-2025 Tim Angus
 * Copyright © 2013-2025 Tom Freeman
 *
 * This file is part of Graphia.
 *
 * Graphia is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Graphia is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Graphia.  If not, see <http://www.gnu.org/licenses/>.
 */

// The fraction of a pixel's area that lies below offset, measured along across from its centre
float boxWithin(vec2 across, float offset)
{
    float wider = max(abs(across.x), abs(across.y));
    float narrower = min(abs(across.x), abs(across.y));

    if(narrower < 0.0001)
        return clamp(0.5 + (offset / wider), 0.0, 1.0);

    // Projected across the line, the box is a trapezium
    float outer = (wider + narrower) * 0.5;
    float inner = (wider - narrower) * 0.5;

    if(offset <= -outer)
        return 0.0;

    if(offset < -inner)
        return ((offset + outer) * (offset + outer)) / (2.0 * wider * narrower);

    if(offset <= inner)
        return 0.5 + (offset / wider);

    if(offset < outer)
        return 1.0 - (((outer - offset) * (outer - offset)) / (2.0 * wider * narrower));

    return 1.0;
}
