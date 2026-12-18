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

#ifndef FORCEDIRECTEDMETALAYOUT_H
#define FORCEDIRECTEDMETALAYOUT_H

#include "layout.h"

#include "app/layout/gpu/gpucomputecontext.h"
#include "app/layout/gpu/forcedirectedprograms.h"

#include <memory>

class QOffscreenSurface;

class ForceDirectedMetaLayout : public MetaLayout
{
public:
    explicit ForceDirectedMetaLayout(QOffscreenSurface& surface);

    GpuComputeContext* context();

    ForceDirectedPrograms& programs(Layout::Dimensionality dimensionality);

    void execute(Layout::Dimensionality) override {}

private:
    QOffscreenSurface* _surface = nullptr;
    bool _contextCreationAttempted = false;

    std::unique_ptr<GpuComputeContext> _context;

    std::unique_ptr<ForceDirectedPrograms> _twoDeePrograms;
    std::unique_ptr<ForceDirectedPrograms> _threeDeePrograms;
};

#endif // FORCEDIRECTEDMETALAYOUT_H
