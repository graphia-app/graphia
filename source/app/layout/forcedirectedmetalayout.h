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
#include "app/layout/gpu/forcedirectedsimulation.h"

#include "shared/graph/elementid.h"

#include <memory>
#include <vector>

class GpuForceDirectedLayout;
class LayoutSettings;
class QOffscreenSurface;

class ForceDirectedMetaLayout : public MetaLayout
{
public:
    ForceDirectedMetaLayout(QOffscreenSurface& surface, const LayoutSettings& settings);

    GpuComputeContext* context();

    ForceDirectedPrograms& programs(Layout::Dimensionality dimensionality);

    void addToBatch(GpuForceDirectedLayout* layout);
    void removeFromBatch(GpuForceDirectedLayout* layout);
    void invalidateBatch() { _rebuildRequired = true; }

    void execute(Layout::Dimensionality dimensionality) override;

private:
    QOffscreenSurface* _surface = nullptr;
    const LayoutSettings* _settings = nullptr;
    bool _contextCreationAttempted = false;

    std::unique_ptr<GpuComputeContext> _context;

    std::unique_ptr<ForceDirectedPrograms> _twoDeePrograms;
    std::unique_ptr<ForceDirectedPrograms> _threeDeePrograms;

    std::vector<GpuForceDirectedLayout*> _batchedLayouts;

    std::unique_ptr<ForceDirectedSimulation> _batchSimulation;
    ForceDirectedPrograms* _batchPrograms = nullptr;

    std::vector<NodeId> _batchNodeIds;

    bool _rebuildRequired = true;

    void buildBatch(ForceDirectedPrograms& programs);
};

#endif // FORCEDIRECTEDMETALAYOUT_H
