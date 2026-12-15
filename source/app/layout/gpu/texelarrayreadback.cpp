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

#include "texelarrayreadback.h"

#include "texelarray.h"

#include <QDebug>
#include <QtGlobal>

#include <cstring>
#include <utility>

TexelArrayReadback::TexelArrayReadback()
{
    resolveOpenGLFunctions();
    glGenBuffers(1, &_buffer);
}

TexelArrayReadback::~TexelArrayReadback()
{
    glDeleteBuffers(1, &_buffer);
}

void TexelArrayReadback::request(TexelArray& source)
{
    const auto size = source.capacity() * sizeof(QVector4D);

    glBindBuffer(GL_PIXEL_PACK_BUFFER, _buffer);

    if(size != _bufferSize)
    {
        glBufferData(GL_PIXEL_PACK_BUFFER, static_cast<GLsizeiptr>(size), nullptr, GL_STREAM_READ);
        _bufferSize = size;
    }

    _framebuffer.readFrom(source);
    glReadPixels(0, 0, source.width(), source.height(), GL_RGBA, GL_FLOAT, nullptr);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);

    _pending = true;
}

bool TexelArrayReadback::read(TexelArray& source, std::span<QVector4D> texels)
{
    Q_ASSERT(texels.size() == source.capacity());

#ifdef Q_OS_WASM
    // WebGL has no way to map a buffer, so it waits
    _framebuffer.readFrom(source);
    glReadPixels(0, 0, source.width(), source.height(), GL_RGBA, GL_FLOAT, texels.data());

    return true;
#else
    if(!_pending)
        request(source);

    glBindBuffer(GL_PIXEL_PACK_BUFFER, _buffer);
    const auto* mapped = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0,
        static_cast<GLsizeiptr>(texels.size_bytes()), GL_MAP_READ_BIT);

    if(mapped != nullptr)
    {
        std::memcpy(texels.data(), mapped, texels.size_bytes());
        glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
    }

    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);

    request(source);

    if(mapped == nullptr && !std::exchange(_failureReported, true))
        qWarning() << "TexelArrayReadback: the device's results couldn't be read";

    return mapped != nullptr;
#endif
}
