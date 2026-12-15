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

#ifndef TEXELARRAY_H
#define TEXELARRAY_H

#include "app/rendering/openglfunctions.h"

#include <cstddef>

class QOpenGLShaderProgram;

// For the purposes of GPGPU compute; texelarray.glsl is the shader side
class TexelArray : public OpenGLFunctions
{
public:
    TexelArray(size_t size, int width, GLenum internalFormat);
    ~TexelArray() override;

    TexelArray(const TexelArray&) = delete;
    TexelArray& operator=(const TexelArray&) = delete;

    size_t size() const { return _size; }
    int width() const { return _width; }
    int height() const { return _height; }

    size_t capacity() const;

    GLuint texture() const { return _texture; }

    void resize(size_t size);
    void upload(const void* data);
    void bind(QOpenGLShaderProgram& program, const char* name, int unit);

private:
    size_t _size = 0;
    int _width = 0;
    int _height = 0;
    GLenum _internalFormat = 0;

    GLuint _texture = 0;
};

#endif // TEXELARRAY_H
