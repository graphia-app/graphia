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

#include "gpucomputecontext.h"

#include "app/rendering/openglfunctions.h"

GpuComputeContext::GpuComputeContext(QOffscreenSurface& surface)
{
    auto* currentSurface = &surface;

#ifdef Q_OS_WASM
    _surface.setFormat(OpenGLFunctions::minimumFormat());
    _surface.create();
    currentSurface = &_surface;
#endif

    _context.setFormat(OpenGLFunctions::minimumFormat());

    if(!_context.create() || !_context.makeCurrent(currentSurface))
        return;

    // Nothing drawn has vertex attributes, but one of these still has to be bound
    _vertexArray.create();
    _vertexArray.bind();

#ifdef OPENGL_ES
    _valid = _context.hasExtension("GL_EXT_color_buffer_float") &&
        _context.hasExtension("GL_EXT_float_blend");
#else
    _valid = true;
#endif
}

GpuComputeContext::~GpuComputeContext()
{
    if(_context.isValid())
    {
        _vertexArray.destroy();
        _context.doneCurrent();
    }
}
