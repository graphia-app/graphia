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

#include "texelarray.h"

#include <QOpenGLShaderProgram>
#include <QtGlobal>

#include <algorithm>
#include <utility>

static std::pair<GLenum, GLenum> formatAndTypeOf(GLenum internalFormat)
{
    switch(internalFormat)
    {
    case GL_RGBA32F:    return {GL_RGBA, GL_FLOAT};
    case GL_R32F:       return {GL_RED, GL_FLOAT};
    case GL_R32UI:      return {GL_RED_INTEGER, GL_UNSIGNED_INT};
    case GL_RG32UI:     return {GL_RG_INTEGER, GL_UNSIGNED_INT};
    default:            break;
    }

    qFatal("TexelArray: unhandled internal format");
    return {};
}

static int rowsFor(size_t size, int width)
{
    const auto rows = (size + static_cast<size_t>(width) - 1) / static_cast<size_t>(width);
    return std::max(1, static_cast<int>(rows));
}

TexelArray::TexelArray(size_t size, int width, GLenum internalFormat) :
    _width(width), _internalFormat(internalFormat)
{
    resolveOpenGLFunctions();

    glGenTextures(1, &_texture);
    glBindTexture(GL_TEXTURE_2D, _texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    resize(size);
}

TexelArray::~TexelArray()
{
    glDeleteTextures(1, &_texture);
}

size_t TexelArray::capacity() const
{
    return static_cast<size_t>(_width) * static_cast<size_t>(_height);
}

void TexelArray::resize(size_t size)
{
    _size = size;
    _height = rowsFor(size, _width);

    const auto [format, type] = formatAndTypeOf(_internalFormat);

    glBindTexture(GL_TEXTURE_2D, _texture);
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(_internalFormat),
        _width, _height, 0, format, type, nullptr);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void TexelArray::upload(const void* data)
{
    const auto [format, type] = formatAndTypeOf(_internalFormat);

    glBindTexture(GL_TEXTURE_2D, _texture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, _width, _height, format, type, data);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void TexelArray::bind(QOpenGLShaderProgram& program, const char* name, int unit)
{
    glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
    glBindTexture(GL_TEXTURE_2D, _texture);
    program.setUniformValue(name, unit);
}
