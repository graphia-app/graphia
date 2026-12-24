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

#include "tests/common/testenvironment.h"
#include "tests/common/testgraphmodel.h"

#include <QTest>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <vector>

using namespace Qt::Literals::StringLiterals;

namespace
{
// A path, a star, and an isolated node
std::unique_ptr<TestGraphModel> createShapesGraph()
{
    return std::make_unique<TestGraphModel>(QStringList
    {
        u"a-b"_s, u"b-c"_s, u"c-d"_s,
        u"x-p"_s, u"x-q"_s, u"x-r"_s,
        u"z"_s
    });
}

// Two cliques of four nodes, joined by a single edge
const QStringList twoCliquesEdges =
{
    u"a1-a2"_s, u"a1-a3"_s, u"a1-a4"_s, u"a2-a3"_s, u"a2-a4"_s, u"a3-a4"_s,
    u"b1-b2"_s, u"b1-b3"_s, u"b1-b4"_s, u"b2-b3"_s, u"b2-b4"_s, u"b3-b4"_s,
    u"a1-b1"_s
};

std::unique_ptr<TestGraphModel> createTwoCliquesGraph()
{
    return std::make_unique<TestGraphModel>(twoCliquesEdges);
}

// The edges of a clique of n nodes, named prefix0 to prefix(n - 1)
QStringList cliqueEdges(const QString& prefix, int n)
{
    QStringList edges;
    for(int i = 0; i < n; i++)
    {
        for(int j = i + 1; j < n; j++)
            edges.append(u"%1%2-%1%3"_s.arg(prefix).arg(i).arg(j));
    }

    return edges;
}

// The nodes of a clique as cliqueEdges names them, separated by spaces
QString cliqueNodes(const QString& prefix, int n)
{
    QStringList nodes;
    nodes.reserve(n);
    for(int i = 0; i < n; i++)
        nodes.append(u"%1%2"_s.arg(prefix).arg(i));

    return nodes.join(u' ');
}

const QStringList twoCliquesPartition = {u"a1 a2 a3 a4"_s, u"b1 b2 b3 b4"_s};

// The clusters whose nodes can't all reach each other through edges within the cluster
QStringList disconnectedClusters(TestGraphModel& model, const QString& attributeName)
{
    const auto& graph = model.graph();
    const auto attribute = model.graphModel().attributeValueByName(attributeName);

    std::map<QString, std::vector<NodeId>> clusters;
    for(const auto nodeId : graph.nodeIds())
        clusters[attribute.stringValueOf(nodeId)].push_back(nodeId);

    QStringList disconnected;
    for(const auto& [cluster, nodeIds] : clusters)
    {
        std::set<NodeId> reached{nodeIds.front()};
        std::vector<NodeId> toVisit{nodeIds.front()};

        while(!toVisit.empty())
        {
            const auto nodeId = toVisit.back();
            toVisit.pop_back();

            for(const auto neighbourId : graph.neighboursOf(nodeId))
            {
                if(attribute.stringValueOf(neighbourId) == cluster && reached.insert(neighbourId).second)
                    toVisit.push_back(neighbourId);
            }
        }

        if(reached.size() != nodeIds.size())
            disconnected.append(cluster); // clazy:exclude=reserve-candidates
    }

    return disconnected;
}
} // namespace

namespace
{
class TestAnalysisTransforms : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        TestEnvironment::initialise();
    }

    void pageRank_data()
    {
        QTest::addColumn<QString>("node");
        QTest::addColumn<double>("expected");

        // Independently computed; the values in each component are scaled so that the maximum is 1
        QTest::newRow("path end")       << u"a"_s << 0.555556;
        QTest::newRow("path middle")    << u"b"_s << 1.0;
        QTest::newRow("path middle 2")  << u"c"_s << 1.0;
        QTest::newRow("path end 2")     << u"d"_s << 0.555556;
        QTest::newRow("star centre")    << u"x"_s << 1.0;
        QTest::newRow("star leaf")      << u"p"_s << 0.372549;
        QTest::newRow("isolated")       << u"z"_s << 1.0;
    }

    void pageRank()
    {
        QFETCH(const QString, node);
        QFETCH(const double, expected);

        auto model = createShapesGraph();
        QCOMPARE(model->applyTransforms({u"PageRank"_s}), QStringList{});

        const auto actual = model->nodeNumericValue(u"NodePageRank"_s, node);
        QVERIFY2(std::abs(actual - expected) < 1e-4,
            qPrintable(u"%1 != %2"_s.arg(actual).arg(expected)));
    }

    void eccentricity_data()
    {
        QTest::addColumn<QString>("node");
        QTest::addColumn<int>("expected");

        QTest::newRow("path end")       << u"a"_s << 3;
        QTest::newRow("path middle")    << u"b"_s << 2;
        QTest::newRow("star centre")    << u"x"_s << 1;
        QTest::newRow("star leaf")      << u"p"_s << 2;
        QTest::newRow("isolated")       << u"z"_s << 0;
    }

    void eccentricity()
    {
        QFETCH(const QString, node);
        QFETCH(const int, expected);

        auto model = createShapesGraph();
        QCOMPARE(model->applyTransforms({u"Eccentricity"_s}), QStringList{});
        QCOMPARE(model->nodeValue(u"NodeEccentricity"_s, node), QString::number(expected));
    }

    // More nodes than are searched from at once, in components of different sizes
    void eccentricityOfLongPaths()
    {
        const std::map<QString, int> pathLengths{{u"a"_s, 150}, {u"b"_s, 7}, {u"c"_s, 70}};

        QStringList edges;
        for(const auto& [prefix, length] : pathLengths)
        {
            for(int i = 0; i < length; i++)
                edges.append(u"%1%2-%1%3"_s.arg(prefix).arg(i).arg(i + 1));
        }

        TestGraphModel model(edges);
        QCOMPARE(model.applyTransforms({u"Eccentricity"_s}), QStringList{});

        for(const auto& [prefix, length] : pathLengths)
        {
            for(int i = 0; i <= length; i++)
            {
                QCOMPARE(model.nodeValue(u"NodeEccentricity"_s, u"%1%2"_s.arg(prefix).arg(i)),
                    QString::number(std::max(i, length - i)));
            }
        }
    }

    void nodeBetweenness_data()
    {
        QTest::addColumn<QString>("node");
        QTest::addColumn<double>("expected");

        QTest::newRow("path end")       << u"a"_s << 0.0;
        QTest::newRow("path middle")    << u"b"_s << 2.0;
        QTest::newRow("path middle 2")  << u"c"_s << 2.0;
        QTest::newRow("star centre")    << u"x"_s << 3.0;
        QTest::newRow("star leaf")      << u"p"_s << 0.0;
        QTest::newRow("isolated")       << u"z"_s << 0.0;
    }

    void nodeBetweenness()
    {
        QFETCH(const QString, node);
        QFETCH(const double, expected);

        auto model = createShapesGraph();
        QCOMPARE(model->applyTransforms({u"Betweenness"_s}), QStringList{});
        QCOMPARE(model->nodeNumericValue(u"NodeBetweenness"_s, node), expected);
    }

    void edgeBetweenness_data()
    {
        QTest::addColumn<QString>("from");
        QTest::addColumn<QString>("to");
        QTest::addColumn<double>("expected");

        QTest::newRow("path end")       << u"a"_s << u"b"_s << 3.0;
        QTest::newRow("path middle")    << u"b"_s << u"c"_s << 4.0;
        QTest::newRow("star")           << u"x"_s << u"p"_s << 3.0;
    }

    void edgeBetweenness()
    {
        QFETCH(const QString, from);
        QFETCH(const QString, to);
        QFETCH(const double, expected);

        auto model = createShapesGraph();
        QCOMPARE(model->applyTransforms({u"Betweenness"_s}), QStringList{});
        QCOMPARE(model->edgeNumericValue(u"EdgeBetweenness"_s, from, to), expected);
    }

    // The a-b and b-a edges are distinct routes between a and b, so they share
    // the shortest paths that pass between them
    void reciprocalEdgeBetweenness()
    {
        TestGraphModel model({u"d-a"_s, u"a-b"_s, u"b-a"_s, u"b-c"_s});
        QCOMPARE(model.applyTransforms({u"Betweenness"_s}), QStringList{});

        QCOMPARE(model.nodeNumericValue(u"NodeBetweenness"_s, u"d"_s), 0.0);
        QCOMPARE(model.nodeNumericValue(u"NodeBetweenness"_s, u"a"_s), 2.0);
        QCOMPARE(model.nodeNumericValue(u"NodeBetweenness"_s, u"b"_s), 2.0);
        QCOMPARE(model.nodeNumericValue(u"NodeBetweenness"_s, u"c"_s), 0.0);

        QCOMPARE(model.edgeNumericValue(u"EdgeBetweenness"_s, u"d"_s, u"a"_s), 3.0);
        QCOMPARE(model.edgeNumericValue(u"EdgeBetweenness"_s, u"a"_s, u"b"_s), 2.0);
        QCOMPARE(model.edgeNumericValue(u"EdgeBetweenness"_s, u"b"_s, u"a"_s), 2.0);
        QCOMPARE(model.edgeNumericValue(u"EdgeBetweenness"_s, u"b"_s, u"c"_s), 3.0);
    }

    // Each diamond in the chain doubles the number of shortest paths along it, giving 2^70 in all
    void manyShortestPathsBetweenness()
    {
        const int numDiamonds = 70;

        QStringList edges;
        for(int i = 0; i < numDiamonds; i++)
        {
            for(const auto& side : {u"top"_s, u"bottom"_s})
            {
                edges.append(u"joint%2-%1%2"_s.arg(side).arg(i));
                edges.append(u"%1%2-joint%3"_s.arg(side).arg(i).arg(i + 1));
            }
        }

        TestGraphModel model(edges);
        QCOMPARE(model.applyTransforms({u"Betweenness"_s}), QStringList{});

        // The middle joint is between the 105 nodes to its left and the 105 to its right, and
        // is on one of the two paths between the top and bottom of each diamond it's part of
        QCOMPARE(model.nodeNumericValue(u"NodeBetweenness"_s, u"joint35"_s), (105.0 * 105.0) + 1.0);
        QCOMPARE(model.nodeNumericValue(u"NodeBetweenness"_s, u"joint0"_s), 0.5);
    }

    void clustering_data()
    {
        QTest::addColumn<QString>("transform");
        QTest::addColumn<QString>("clusterAttribute");
        QTest::addColumn<QString>("sizeAttribute");

        QTest::newRow("louvain") << u"LouvainCluster"_s
            << u"LouvainCluster"_s << u"LouvainClusterSize"_s;
        QTest::newRow("leiden") << u"LeidenCluster"_s
            << u"LeidenCluster"_s << u"LeidenClusterSize"_s;
        QTest::newRow("mcl") << u"MCLCluster"_s
            << u"MCLCluster"_s << u"MCLClusterSize"_s;
    }

    void clustering()
    {
        QFETCH(const QString, transform);
        QFETCH(const QString, clusterAttribute);
        QFETCH(const QString, sizeAttribute);

        auto model = createTwoCliquesGraph();
        QCOMPARE(model->applyTransforms({transform}), QStringList{});
        QCOMPARE(model->nodePartition(clusterAttribute), twoCliquesPartition);

        for(const auto nodeId : model->graph().nodeIds())
        {
            const auto name = model->graphModel().nodeName(nodeId);
            QCOMPARE(model->nodeValue(sizeAttribute, name), u"4"_s);
        }
    }

    void clusteringGranularityTypes_data()
    {
        QTest::addColumn<QString>("transform");

        QTest::newRow("louvain") << u"LouvainCluster"_s;
        QTest::newRow("leiden") << u"LeidenCluster"_s;
    }

    // A granularity written as an integer is the same number written with a decimal point
    void clusteringGranularityTypes()
    {
        QFETCH(const QString, transform);

        for(const auto& granularity : {u"0"_s, u"1"_s})
        {
            auto integerModel = createTwoCliquesGraph();
            QCOMPARE(integerModel->applyTransforms({u"%1 with Granularity = %2"_s.arg(transform, granularity)}), QStringList{});

            auto decimalModel = createTwoCliquesGraph();
            QCOMPARE(decimalModel->applyTransforms({u"%1 with Granularity = %2.0"_s.arg(transform, granularity)}), QStringList{});

            QCOMPARE(integerModel->nodePartition(transform), decimalModel->nodePartition(transform));
        }

        auto model = createTwoCliquesGraph();
        const auto attributeNames = model->graphModel().attributeNames();
        QVERIFY(!model->applyTransforms({u"%1 with Granularity = \"fine\""_s.arg(transform)}).isEmpty());
        QVERIFY(model->graphModel().attributeNames() == attributeNames);
    }

    // A node whose neighbours include a hub with a little over a thousand neighbours of its
    // own: after expansion, its column has over 10% of its mass in values small enough to be
    // pruned, but fewer values in all than MCL keeps when it recovers pruned mass
    void mclRecoveryWithFewValues()
    {
        QStringList edges;
        edges.reserve(7 + 1 + 1198);
        for(int i = 0; i < 7; i++)
            edges.append(u"j-l%1"_s.arg(i));

        edges.append(u"j-k"_s);

        for(int i = 0; i < 1198; i++)
            edges.append(u"k-m%1"_s.arg(i));

        TestGraphModel model(edges);
        QCOMPARE(model.applyTransforms({u"MCLCluster"_s}), QStringList{});

        // j's leaves are clustered with it
        QCOMPARE(model.nodeValue(u"MCLCluster"_s, u"l0"_s), model.nodeValue(u"MCLCluster"_s, u"j"_s));
        QCOMPARE(model.nodeValue(u"MCLCluster"_s, u"l6"_s), model.nodeValue(u"MCLCluster"_s, u"j"_s));
    }

    // The hub's column has so many values after expansion that MCL keeps only the largest, but
    // they hold too little of the column's mass, so it then recovers more of them
    void mclRecoveryAfterSelection()
    {
        QStringList edges;
        edges.reserve(2000);
        for(int i = 0; i < 2000; i++)
            edges.append(u"h-s%1"_s.arg(i));

        TestGraphModel model(edges);
        QCOMPARE(model.applyTransforms({u"MCLCluster"_s}), QStringList{});

        QCOMPARE(model.nodePartition(u"MCLCluster"_s).size(), 1);
        QCOMPARE(model.nodeValue(u"MCLClusterSize"_s, u"h"_s), u"2001"_s);
    }

    // Nodes that MCL finds attracted to two clusters; each is put in only one of them
    void mclNodesBetweenClusters_data()
    {
        QTest::addColumn<QStringList>("edges");
        QTest::addColumn<QStringList>("partition");

        QTest::newRow("path")
            << QStringList{u"a-b"_s, u"b-c"_s, u"c-d"_s, u"d-e"_s}
            << QStringList{u"a b c d e"_s};
        QTest::newRow("one edge to each of two cliques")
            << (cliqueEdges(u"a"_s, 5) + cliqueEdges(u"b"_s, 5) + QStringList{u"a0-m"_s, u"m-b0"_s})
            << QStringList{u"a0 a1 a2 a3 a4 m"_s, u"b0 b1 b2 b3 b4"_s};
        QTest::newRow("two edges to each of two cliques")
            << (cliqueEdges(u"a"_s, 4) + cliqueEdges(u"b"_s, 4) + QStringList{u"a0-m"_s, u"a1-m"_s, u"m-b0"_s, u"m-b1"_s})
            << QStringList{u"a0 a1 a2 a3 m"_s, u"b0 b1 b2 b3"_s};
        QTest::newRow("one edge to each of three cliques")
            << (cliqueEdges(u"a"_s, 4) + cliqueEdges(u"b"_s, 4) + cliqueEdges(u"c"_s, 4) +
                QStringList{u"a0-m"_s, u"b0-m"_s, u"c0-m"_s})
            << QStringList{u"a0 a1 a2 a3 m"_s, u"b0 b1 b2 b3"_s, u"c0 c1 c2 c3"_s};
    }

    void mclNodesBetweenClusters()
    {
        QFETCH(const QStringList, edges);
        QFETCH(const QStringList, partition);

        TestGraphModel model(edges);
        QCOMPARE(model.applyTransforms({u"MCLCluster"_s}), QStringList{});
        QCOMPARE(model.nodePartition(u"MCLCluster"_s), partition);
    }

    void weightedClustering_data()
    {
        QTest::addColumn<QString>("transform");

        QTest::newRow("louvain") << u"WeightedLouvainCluster"_s;
        QTest::newRow("leiden") << u"WeightedLeidenCluster"_s;
    }

    void weightedClustering()
    {
        QFETCH(const QString, transform);

        auto model = createTwoCliquesGraph();

        // Weight the edges so that the strongest grouping no longer follows the cliques
        std::map<std::pair<QString, QString>, double> weights;
        for(const auto& edgeName : twoCliquesEdges)
        {
            const auto nodes = edgeName.split(u'-');
            weights[{nodes.at(0), nodes.at(1)}] = 1.0;
        }

        weights[{u"a1"_s, u"b1"_s}] = 100.0;
        model->addEdgeAttribute(u"Weight"_s, weights);

        QCOMPARE(model->applyTransforms({u"%1 using $Weight"_s.arg(transform)}), QStringList{});

        const auto partition = model->nodePartition(transform);
        QVERIFY2(partition.contains(u"a1 b1"_s), qPrintable(partition.join(u", "_s)));
    }

    void weightedClusteringIsScaleInvariant_data()
    {
        QTest::addColumn<QString>("transform");

        QTest::newRow("louvain") << u"WeightedLouvainCluster"_s;
        QTest::newRow("leiden") << u"WeightedLeidenCluster"_s;
    }

    // Weighting every edge equally gives the clusters of the unweighted graph, whatever the weight
    void weightedClusteringIsScaleInvariant()
    {
        QFETCH(const QString, transform);

        for(const auto weight : {0.1, 1.0, 10.0})
        {
            auto model = createTwoCliquesGraph();

            std::map<std::pair<QString, QString>, double> weights;
            for(const auto& edgeName : twoCliquesEdges)
            {
                const auto nodes = edgeName.split(u'-');
                weights[{nodes.at(0), nodes.at(1)}] = weight;
            }

            model->addEdgeAttribute(u"Weight"_s, weights);

            QCOMPARE(model->applyTransforms({u"%1 using $Weight"_s.arg(transform)}), QStringList{});
            QCOMPARE(model->nodePartition(transform), twoCliquesPartition);
        }
    }

    // Cliques in a ring, each joined to the next by a single edge
    void leidenRingOfCliques()
    {
        const int numCliques = 6;
        QStringList edges;
        QStringList partition;
        partition.reserve(numCliques);

        for(int i = 0; i < numCliques; i++)
        {
            const auto prefix = QString(QChar(u'a' + i));
            const auto nextPrefix = QString(QChar(u'a' + ((i + 1) % numCliques)));
            edges.append(cliqueEdges(prefix, 5));
            edges.append(u"%1%2-%3%4"_s.arg(prefix).arg(0).arg(nextPrefix).arg(4)); // clazy:exclude=reserve-candidates

            partition.append(cliqueNodes(prefix, 5));
        }

        TestGraphModel model(edges);
        QCOMPARE(model.applyTransforms({u"LeidenCluster"_s}), QStringList{});
        QCOMPARE(model.nodePartition(u"LeidenCluster"_s), partition);
    }

    void leidenClustersAreConnected_data()
    {
        QTest::addColumn<QStringList>("edges");

        // Louvain, at the default granularity, puts two parts of this graph with no edge between them in one cluster
        QTest::newRow("disconnected by Louvain") << u"n0-n14 n0-n16 n1-n9 n1-n10 n1-n14 n1-n15 n2-n8 n2-n12 n2-n20 n3-n11 "
            "n3-n17 n4-n16 n5-n13 n5-n20 n6-n17 n7-n8 n7-n18 n10-n11 n10-n13 n10-n18 n11-n14 n11-n18 n15-n18"_s.split(u' ');

        // Moving nodes alone, without the refinement, does the same to this one
        QTest::newRow("disconnected without refinement") << u"n0-n2 n0-n15 n0-n23 n1-n4 n1-n24 n2-n11 n2-n20 n2-n23 "
            "n4-n6 n6-n9 n6-n23 n8-n11 n8-n21 n9-n17 n10-n16 n10-n23 n12-n15 n17-n18 n18-n22 n18-n24 n20-n21"_s.split(u' ');
    }

    void leidenClustersAreConnected()
    {
        QFETCH(const QStringList, edges);

        for(int granularity = 0; granularity <= 10; granularity++)
        {
            const auto granularityText = QString::number(granularity / 10.0, 'f', 1);

            TestGraphModel model(edges);
            QCOMPARE(model.applyTransforms({u"LeidenCluster with Granularity = %1"_s.arg(granularityText)}), QStringList{});

            const auto disconnected = disconnectedClusters(model, u"LeidenCluster"_s);
            QVERIFY2(disconnected.isEmpty(), qPrintable(u"Granularity %1: %2"_s.arg(granularityText, disconnected.join(u", "_s))));
        }
    }
};
} // namespace

QTEST_MAIN(TestAnalysisTransforms)
#include "tst_analysistransforms.moc"
