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

#include "enrichmentcalculator.h"

#include "shared/graph/igraphmodel.h"
#include "shared/graph/igraph.h"
#include "shared/commands/icommand.h"

#include "shared/utils/container.h"
#include "shared/utils/random.h"

#include "shared/attributes/iattribute.h"

#include <QString>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <random>

using namespace Qt::Literals::StringLiterals;

static double combineLogs(double n, double r)
{
    // NOLINTNEXTLINE(concurrency-mt-unsafe)
    return std::lgamma(n + 1) - std::lgamma(r + 1) - std::lgamma(n - r + 1);
}

static double hyperGeometricProb(double x, double r1, double r2, double c1, double c2)
{
    return std::exp(combineLogs(r1, x) + combineLogs(r2, c1 - x) - combineLogs( c1 + c2, c1));
}

/*
 *  A: Selected In Category
 *  B: Not Selected In Category
 *  C: Selected NOT In Category
 *  D: Not Selected NOT In Category
 */
double EnrichmentCalculator::fishers(size_t a, size_t b, size_t c, size_t d)
{
    const auto ab = static_cast<double>(a + b);
    const auto cd = static_cast<double>(c + d);
    const auto ac = static_cast<double>(a + c);
    const auto bd = static_cast<double>(b + d);

    double twoPval = 0.0;

    // range of variation
    const double lm = (ac < cd) ? 0.0 : ac - cd;
    const double um = (ac < ab) ? ac  : ab;

    // Tables as probable as the observed one are included, but rounding errors may make
    // them appear slightly more probable, so allow some tolerance, as R's fisher.test does
    const double crit = hyperGeometricProb(static_cast<double>(a), ab, cd, ac, bd) * (1.0 + 1e-7);

    for(auto x = static_cast<int>(lm); x <= static_cast<int>(um); x++)
    {
        const double prob = hyperGeometricProb(static_cast<double>(x), ab, cd, ac, bd);

        if(prob <= crit)
            twoPval += prob;
    }

    // The sum may be slightly over 1, again due to rounding errors
    return std::min(twoPval, 1.0);
}

EnrichmentTableModel::Table EnrichmentCalculator::overRepAgainstEachAttribute(
    const QString& attributeAName, const QString& attributeBName,
    IGraphModel* graphModel, ICommand& command)
{
    // Count of attribute values within the attribute
    std::map<QString, size_t> attributeValueEntryCountATotal;
    std::map<QString, size_t> attributeValueEntryCountBTotal;
    EnrichmentTableModel::Table tableModel;

    for(const auto nodeId : graphModel->graph().nodeIds())
    {
        const auto* attributeA = graphModel->attributeByName(attributeAName);
        const auto* attributeB = graphModel->attributeByName(attributeBName);
        const auto& stringAttributeA = attributeA->stringValueOf(nodeId);
        const auto& stringAttributeB = attributeB->stringValueOf(nodeId);

        if(!stringAttributeA.isEmpty())
            ++attributeValueEntryCountATotal[stringAttributeA];

        if(!stringAttributeB.isEmpty())
            ++attributeValueEntryCountBTotal[stringAttributeB];
    }

    // Comparing

    uint64_t progress = 0;
    const auto iterations = static_cast<uint64_t>(attributeValueEntryCountBTotal.size() *
        attributeValueEntryCountATotal.size());

    // Get all the nodeIds for each AttributeFor value
    // Maps of vectors uhoh.
    const auto* attributeA = graphModel->attributeByName(attributeAName);
    const auto* attributeB = graphModel->attributeByName(attributeBName);

    std::map<QString, std::vector<NodeId>> nodeIdsForAttributeValue;
    for(const auto nodeId : graphModel->graph().nodeIds())
    {
        const auto& value = attributeA->stringValueOf(nodeId);

        if(!value.isEmpty())
            nodeIdsForAttributeValue[value].push_back(nodeId); // clazy:exclude=reserve-candidates
    }

    for(const auto& attributeValueA : u::keysFor(attributeValueEntryCountATotal))
    {
        const auto& selectedNodes = nodeIdsForAttributeValue[attributeValueA];

        for(const auto& attributeValueB : u::keysFor(attributeValueEntryCountBTotal))
        {
            EnrichmentTableModel::Row row(EnrichmentTableModel::Results::NumResultColumns);
            command.setProgress(static_cast<int>(progress * 100U / iterations));
            progress++;

            const auto n = graphModel->graph().numNodes();

            const auto selectedInCategory = static_cast<size_t>(std::ranges::count_if(selectedNodes,
                [&](NodeId nodeId) { return attributeB->stringValueOf(nodeId) == attributeValueB; }));

            const auto r1 = attributeValueEntryCountBTotal[attributeValueB];
            const auto fexp = static_cast<double>(r1) / static_cast<double>(n);
            auto stdevs = doRandomSampling(static_cast<int>(selectedNodes.size()), fexp);

            const auto expectedNo = (static_cast<double>(r1) / static_cast<double>(n)) *
                static_cast<double>(selectedNodes.size());
            const auto expectedDev = stdevs.at(0) * static_cast<double>(selectedNodes.size());

            const auto nonSelectedInCategory = r1 - selectedInCategory;
            const auto c1 = selectedNodes.size();
            const auto selectedNotInCategory = c1 - selectedInCategory;
            const auto c2 = n - c1;
            const auto nonSelectedNotInCategory = c2 - nonSelectedInCategory;
            const auto f = fishers(selectedInCategory, nonSelectedInCategory, selectedNotInCategory, nonSelectedNotInCategory);

            row.at(EnrichmentTableModel::Results::SelectionA) = attributeValueA;
            row.at(EnrichmentTableModel::Results::SelectionB) = attributeValueB;
            row.at(EnrichmentTableModel::Results::Observed) = u"%1 of %2"_s
                .arg(selectedInCategory)
                .arg(selectedNodes.size());
            row.at(EnrichmentTableModel::Results::ExpectedTrial) = u"%1 ± %2 of %3"_s
                .arg(QString::number(expectedNo, 'f', 2),
                QString::number(expectedDev, 'f', 2),
                QString::number(selectedNodes.size()));
            row.at(EnrichmentTableModel::Results::OverRep) = static_cast<double>(selectedInCategory) / expectedNo;
            row.at(EnrichmentTableModel::Results::Fishers) = f;
            row.at(EnrichmentTableModel::Results::BonferroniAdjusted) =
                std::min(1.0, f * static_cast<double>(iterations));

            tableModel.push_back(row);
        }
    }

    return tableModel;
}

std::vector<double> EnrichmentCalculator::doRandomSampling(int sampleCount, double expectedFrequency)
{
    const size_t NUMBER_OF_TRIALS = 1000;
    std::vector<double> observed(NUMBER_OF_TRIALS);
    std::vector<double> overRepresentation(NUMBER_OF_TRIALS);
    double observationAvg = 0.0;
    double overRepresentationAvg = 0.0;
    double observationStdDev = 0.0;
    double overRepresentationStdDev = 0.0;

    auto seededGenerator = u::randomGenerator();
    auto distribution = std::uniform_real_distribution<>(0.0f, 1.0f);

    for(size_t i = 0; i < NUMBER_OF_TRIALS; i++)
    {
        int hits = 0;
        for(int j = 0; j < sampleCount; j++)
        {
            if(static_cast<double>(distribution(seededGenerator)) <= expectedFrequency)
                hits++;
        }

        observed.at(i) = hits / static_cast<double>(sampleCount);
        overRepresentation.at(i) = observed.at(i) / expectedFrequency;
        observationAvg += observed.at(i);
        overRepresentationAvg += overRepresentation.at(i);
    }

    observationAvg = observationAvg / static_cast<double>(NUMBER_OF_TRIALS);
    overRepresentationAvg = overRepresentationAvg / static_cast<double>(NUMBER_OF_TRIALS);

    for(size_t i = 0; i < NUMBER_OF_TRIALS; i++)
    {
        observationStdDev += (observed.at(i) - observationAvg) * (observed.at(i) - observationAvg);
        overRepresentationStdDev += (overRepresentation.at(i) - overRepresentationAvg) * (overRepresentation.at(i) - overRepresentationAvg);
    }

    observationStdDev = std::sqrt(observationStdDev / static_cast<double>(NUMBER_OF_TRIALS));
    overRepresentationStdDev = std::sqrt(overRepresentationStdDev / static_cast<double>(NUMBER_OF_TRIALS));

    return { observationStdDev, overRepresentationStdDev, observationAvg, overRepresentationAvg };
}

