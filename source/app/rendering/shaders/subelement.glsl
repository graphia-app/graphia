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

// Which part of an element a pixel shows, kept in an 8 bit texture

const float SHAFT_SUB_ELEMENT = 0.0;
const float INNER_COLOR_SUB_ELEMENT = 1.0;
const float HEAD_BASE_SUB_ELEMENT = 2.0;
const float HEAD_SIDE_SUB_ELEMENT = 3.0;

float storedSubElement(float subElement) { return subElement / 255.0; }
float subElementFrom(float stored) { return round(stored * 255.0); }
