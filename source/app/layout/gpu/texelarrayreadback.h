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

#ifndef TEXELARRAYREADBACK_H
#define TEXELARRAYREADBACK_H

#include "texelarrayframebuffer.h"

#include "app/rendering/openglfunctions.h"

#include <QVector4D>

#include <cstddef>
#include <span>

class TexelArray;

class TexelArrayReadback : public OpenGLFunctions
{
public:
    TexelArrayReadback();
    ~TexelArrayReadback() override;

    TexelArrayReadback(const TexelArrayReadback&) = delete;
    TexelArrayReadback& operator=(const TexelArrayReadback&) = delete;

    bool read(TexelArray& source, std::span<QVector4D> texels);
    void discardPending() { _pending = false; }

private:
    TexelArrayFramebuffer _framebuffer;

    GLuint _buffer = 0;
    size_t _bufferSize = 0;
    bool _pending = false;

#ifndef Q_OS_WASM
    bool _failureReported = false;
#endif

    void request(TexelArray& source);
};

#endif // TEXELARRAYREADBACK_H
