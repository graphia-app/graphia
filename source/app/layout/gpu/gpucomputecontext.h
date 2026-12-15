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

#ifndef GPUCOMPUTECONTEXT_H
#define GPUCOMPUTECONTEXT_H

#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLVertexArrayObject>

class GpuComputeContext
{
public:
    explicit GpuComputeContext(QOffscreenSurface& surface);
    ~GpuComputeContext();

    GpuComputeContext(const GpuComputeContext&) = delete;
    GpuComputeContext& operator=(const GpuComputeContext&) = delete;

    bool valid() const { return _valid; }

private:
#ifdef Q_OS_WASM
    // WebGL draws only on a canvas made by the thread drawing on it
    QOffscreenSurface _surface;
#endif

    QOpenGLContext _context;
    QOpenGLVertexArrayObject _vertexArray;

    bool _valid = false;
};

#endif // GPUCOMPUTECONTEXT_H
