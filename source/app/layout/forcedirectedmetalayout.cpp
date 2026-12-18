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

#include "forcedirectedmetalayout.h"

#include <QDebug>

#include <utility>

ForceDirectedMetaLayout::ForceDirectedMetaLayout(QOffscreenSurface& surface) :
    _surface(&surface)
{}

GpuComputeContext* ForceDirectedMetaLayout::context()
{
    if(!std::exchange(_contextCreationAttempted, true))
    {
        auto context = std::make_unique<GpuComputeContext>(*_surface);

        if(context->valid())
            _context = std::move(context);
        else
            qWarning() << "Force directed layout unavailable: the GPU can't run it";
    }

    return _context.get();
}

ForceDirectedPrograms& ForceDirectedMetaLayout::programs(Layout::Dimensionality dimensionality)
{
    auto& programs = dimensionality == Layout::Dimensionality::TwoDee ?
        _twoDeePrograms : _threeDeePrograms;

    if(programs == nullptr)
        programs = std::make_unique<ForceDirectedPrograms>(dimensionality);

    return *programs;
}
