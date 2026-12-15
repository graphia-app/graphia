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

#ifndef TEXELARRAYFRAMEBUFFER_H
#define TEXELARRAYFRAMEBUFFER_H

#include "app/rendering/openglfunctions.h"

#include <cstddef>
#include <initializer_list>
#include <span>

class TexelArray;

// Draws into texel arrays, and reads them back
class TexelArrayFramebuffer : public OpenGLFunctions
{
public:
    TexelArrayFramebuffer();
    ~TexelArrayFramebuffer() override;

    TexelArrayFramebuffer(const TexelArrayFramebuffer&) = delete;
    TexelArrayFramebuffer& operator=(const TexelArrayFramebuffer&) = delete;

    void drawInto(std::span<TexelArray* const> targets);
    void drawInto(std::initializer_list<TexelArray*> targets);

    void copyRows(const TexelArray &destination, int firstRow, int numRows);

    void readFrom(TexelArray& source);

private:
    GLuint _framebuffer = 0;
    size_t _numAttached = 0;

    void attach(std::span<TexelArray* const> targets);
};

#endif // TEXELARRAYFRAMEBUFFER_H
