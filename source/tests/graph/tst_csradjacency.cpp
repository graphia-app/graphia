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

#include "app/graph/csradjacency.h"
#include "app/graph/mutablegraph.h"

#include <QString>
#include <QStringList>
#include <QTest>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <map>

using namespace Qt::Literals::StringLiterals;

namespace
{
class TestCSRAdjacency : public QObject
{
    Q_OBJECT

private slots:
    void neighbours()
    {
        // A triangle with a tail and a loop
        MutableGraph graph;
        std::map<QString, NodeId> nodeIds;
        std::map<NodeId, QString> names;

        for(const auto* name : {"a", "b", "c", "d"})
        {
            const auto nodeId = graph.addNode();
            nodeIds.emplace(QString::fromLatin1(name), nodeId);
            names.emplace(nodeId, QString::fromLatin1(name));
        }

        for(const auto* edge : {"a-b", "b-c", "c-a", "c-d", "d-d"})
        {
            const auto ends = QString::fromLatin1(edge).split(u'-');
            graph.addEdge(nodeIds.at(ends.at(0)), nodeIds.at(ends.at(1)));
        }

        const CSRAdjacency adjacency(graph);
        QCOMPARE(adjacency.numNodes(), 4u);

        const std::map<QString, QStringList> expected
        {
            {u"a"_s, {u"b"_s, u"c"_s}},
            {u"b"_s, {u"a"_s, u"c"_s}},
            {u"c"_s, {u"a"_s, u"b"_s, u"d"_s}},
            {u"d"_s, {u"c"_s, u"d"_s, u"d"_s}},
        };

        QStringList neighbourNames;
        const auto& adjacencyNodeIds = graph.nodeIds();

        for(const auto& [name, expectedNames] : expected)
        {
            const auto found = std::ranges::find(adjacencyNodeIds, nodeIds.at(name));
            QVERIFY(found != adjacencyNodeIds.end());

            const auto index = static_cast<size_t>(std::distance(adjacencyNodeIds.begin(), found));

            const auto neighbours = adjacency.neighboursOf(index);
            neighbourNames.clear();
            neighbourNames.reserve(static_cast<qsizetype>(neighbours.size()));

            for(const auto neighbour : neighbours)
                neighbourNames.append(names.at(adjacencyNodeIds.at(neighbour)));

            neighbourNames.sort();
            QCOMPARE(neighbourNames, expectedNames);
        }
    }

    void edgeIds()
    {
        // Two edges between the same nodes, in opposite directions, and a loop
        MutableGraph graph;
        const auto a = graph.addNode();
        const auto b = graph.addNode();
        graph.addEdge(a, b);
        graph.addEdge(b, a);
        graph.addEdge(b, b);

        const CSRAdjacency adjacency(graph);
        const auto& nodeIds = graph.nodeIds();
        const auto& starts = adjacency.neighbourStarts();
        std::map<EdgeId, int> appearances;

        QCOMPARE(adjacency.neighbourEdgeIds().size(), adjacency.neighbours().size());

        for(size_t node = 0; node < adjacency.numNodes(); node++)
        {
            for(size_t i = starts.at(node); i < starts.at(node + 1); i++)
            {
                const auto edgeId = adjacency.neighbourEdgeIds().at(i);
                const auto neighbour = adjacency.neighbours().at(i);

                QCOMPARE(graph.edgeById(edgeId).oppositeId(nodeIds.at(node)), nodeIds.at(neighbour));
                appearances[edgeId]++;
            }
        }

        QCOMPARE(appearances.size(), graph.edgeIds().size());
        for(const auto& [edgeId, count] : appearances)
            QCOMPARE(count, 2);
    }
};
} // namespace

QTEST_GUILESS_MAIN(TestCSRAdjacency)
#include "tst_csradjacency.moc"
