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

#ifndef TEXELREDUCTION_H
#define TEXELREDUCTION_H

#include "texelarray.h"

#include "app/rendering/openglfunctions.h"

#include <cstddef>
#include <deque>

class QOpenGLShaderProgram;
class TexelArrayFramebuffer;

class TexelReduction : public OpenGLFunctions
{
public:
    static const size_t ChunkSize;

    TexelReduction(size_t inputSize, size_t numOutputs, GLenum internalFormat);

    void resize(size_t inputSize);

    // The first stage draws with first and subsequent stages draw with reduce
    void run(TexelArrayFramebuffer& framebuffer, QOpenGLShaderProgram& first, QOpenGLShaderProgram& reduce);

    TexelArray& result(size_t output = 0);

private:
    size_t _inputSize = 0;
    size_t _numOutputs = 0;
    GLenum _internalFormat = 0;
    size_t _numStages = 0;

    std::deque<TexelArray> _stages;

    TexelArray& stage(size_t index, size_t output);
};

#endif // TEXELREDUCTION_H
