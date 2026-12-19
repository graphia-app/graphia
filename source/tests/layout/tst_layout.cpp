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

#include "app/layout/centreinglayout.h"
#include "app/layout/circlepackcomponentlayout.h"
#include "app/layout/collision.h"
#include "app/layout/fastinitiallayout.h"
#include "app/layout/layoutsettings.h"
#include "app/layout/nodepositions.h"
#include "app/layout/powerof2gridcomponentlayout.h"
#include "app/layout/randomlayout.h"
#include "app/layout/scalinglayout.h"

#include "app/graph/graph.h"
#include "app/graph/graphmodel.h"
#include "app/maths/conicalfrustum.h"
#include "app/ui/graphcommoninteractor.h"
#include "app/ui/selectionmanager.h"

#include "shared/utils/container.h"

#include <QList>
#include <QTest>
#include <QSignalSpy>
#include <QString>
#include <QStringList>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <numeric>
#include <utility>
#include <vector>

using namespace Qt::Literals::StringLiterals;

static bool finite(const QVector3D& v)
{
    return std::isfinite(v.x()) && std::isfinite(v.y()) && std::isfinite(v.z());
}

// "n0-n1", "n1-n2", ...
static QStringList path(int numNodes)
{
    QStringList edges;
    edges.reserve(numNodes - 1);
    for(int i = 0; i < numNodes - 1; i++)
        edges.append(u"n%1-n%2"_s.arg(i).arg(i + 1));

    return edges;
}

// A complete binary tree
static QStringList binaryTree(int numNodes)
{
    QStringList edges;
    edges.reserve(numNodes - 1);
    for(int i = 1; i < numNodes; i++)
        edges.append(u"n%1-n%2"_s.arg((i - 1) / 2).arg(i));

    return edges;
}

// Each node joined to the next along each axis, in as many dimensions as there are sides
static QStringList lattice(const std::vector<int>& sides)
{
    int numNodes = 1;
    for(const auto side : sides)
        numNodes *= side;

    QStringList edges;
    for(int i = 0; i < numNodes; i++)
    {
        int stride = 1;
        for(const auto side : sides)
        {
            if((i / stride) % side < side - 1)
                edges.append(u"n%1-n%2"_s.arg(i).arg(i + stride));

            stride *= side;
        }
    }

    return edges;
}

namespace
{
class TestLayout : public QObject
{
    Q_OBJECT

    struct Model
    {
        std::unique_ptr<TestGraphModel> _model;
        std::unique_ptr<NodeLayoutPositions> _positions;

        explicit Model(const QStringList& elements) :
            _model(std::make_unique<TestGraphModel>(elements))
        {
            _model->applyTransforms({});
            _positions = std::make_unique<NodeLayoutPositions>(graph());
        }

        const Graph& graph() const { return _model->graph(); }
        GraphModel& graphModel() const { return _model->graphModel(); }
        NodeId nodeId(const QString& name) const { return _model->nodeId(name); }
        const IGraphComponent& component() const
        {
            return *graph().componentById(graph().componentIdOfLargestComponent());
        }

        QVector3D position(const QString& name) const { return _positions->get(nodeId(name)); }
        float distance(const QString& a, const QString& b) const
        {
            return position(a).distanceToPoint(position(b));
        }

        float meanEdgeLength() const
        {
            float total = 0.0f;
            for(const auto edgeId : component().edgeIds())
            {
                const auto& edge = graph().edgeById(edgeId);
                total += _positions->get(edge.sourceId()).distanceToPoint(_positions->get(edge.targetId()));
            }

            return total / static_cast<float>(component().numEdges());
        }
    };

private slots:
    void initTestCase()
    {
        TestEnvironment::initialise();
    }

    void nodePositions()
    {
        Model m({u"a-b"_s});
        auto& positions = *m._positions;
        const auto a = m.nodeId(u"a"_s);
        const auto b = m.nodeId(u"b"_s);

        // Nodes start at the origin
        QCOMPARE(positions.get(a), QVector3D());

        positions.set(a, {2.0f, 4.0f, 6.0f});
        positions.set(b, {4.0f, 0.0f, -2.0f});
        QCOMPARE(positions.get(a), QVector3D(2.0f, 4.0f, 6.0f));
        QCOMPARE(positions.centreOfMass({a, b}), QVector3D(3.0f, 2.0f, 2.0f));

        const auto box = positions.boundingBox({a, b});
        QCOMPARE(box.min(), QVector3D(2.0f, 0.0f, -2.0f));
        QCOMPARE(box.max(), QVector3D(4.0f, 4.0f, 6.0f));
        QCOMPARE(positions.boundingBox({}).volume(), 0.0f);

        // NodePositions' view is scaled and smoothed
        const NodePositions& smoothed = positions;
        positions.setScale(2.0f);
        QCOMPARE(smoothed.get(a), QVector3D(4.0f, 8.0f, 12.0f));
        QCOMPARE(positions.get(a), QVector3D(2.0f, 4.0f, 6.0f));
        QCOMPARE(smoothed.centreOfMass({a, b}), QVector3D(6.0f, 4.0f, 4.0f));

        positions.setScale(1.0f);
        positions.setSmoothing(2);
        positions.set(a, {4.0f, 0.0f, 0.0f});
        QCOMPARE(smoothed.get(a), QVector3D(3.0f, 2.0f, 3.0f));
        QCOMPARE(smoothed.get(std::vector<NodeId>{a, b}),
            (std::vector<QVector3D>{{3.0f, 2.0f, 3.0f}, {2.0f, 0.0f, -1.0f}}));

        // Setting from exact positions fills the history, so there's nothing to smooth
        ExactNodePositions exact(m.graph());
        exact.set(a, {1.0f, 1.0f, 1.0f});
        positions.set(std::vector<NodeId>{a}, exact);
        QCOMPARE(smoothed.get(a), QVector3D(1.0f, 1.0f, 1.0f));

        positions.flatten();
        QCOMPARE(smoothed.get(a), QVector3D(1.0f, 1.0f, 0.0f));
        QCOMPARE(smoothed.get(b), QVector3D(2.0f, 0.0f, 0.0f));

        NodePositions copy(m.graph());
        copy.update(positions);
        QCOMPARE(std::as_const(copy).at(a), QVector3D(1.0f, 1.0f, 0.0f));
        QVERIFY(copy.unlocked());
    }

    void layoutSettings()
    {
        LayoutSettings settings;
        settings.registerSetting(u"Linear"_s, u"Linear"_s, u"A linear setting"_s, 0.0f, 20.0f, 10.0f);
        settings.registerSetting(u"Log"_s, u"Log"_s, u"A log setting"_s,
            1000.0f, 1000000000.0f, 1000000.0f, LayoutSettingScaleType::Log);

        const QSignalSpy spy(&settings, &LayoutSettings::settingChanged);

        QCOMPARE(settings.value(u"Linear"_s), 10.0f);
        QCOMPARE(settings.normalisedValue(u"Linear"_s), 0.5f);
        QCOMPARE(settings.normalisedValue(u"Log"_s), 0.5f);

        // Values are clamped
        settings.setValue(u"Linear"_s, 30.0f);
        QCOMPARE(settings.value(u"Linear"_s), 20.0f);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toString(), u"Linear"_s);
        QCOMPARE(spy.at(0).at(1).toFloat(), 20.0f);

        // Setting the same value again changes nothing
        settings.setValue(u"Linear"_s, 25.0f);
        QCOMPARE(spy.count(), 1);

        settings.setNormalisedValue(u"Linear"_s, 0.25f);
        QCOMPARE(settings.value(u"Linear"_s), 5.0f);

        settings.setNormalisedValue(u"Log"_s, 0.0f);
        QCOMPARE(settings.value(u"Log"_s), 1000.0f);
        settings.setNormalisedValue(u"Log"_s, 1.0f / 6.0f);
        QVERIFY(qFuzzyCompare(settings.value(u"Log"_s), 10000.0f));

        settings.resetValue(u"Linear"_s);
        QCOMPARE(settings.value(u"Linear"_s), 10.0f);
        QCOMPARE(spy.count(), 5);

        const auto* setting = settings.setting(u"Log"_s);
        QVERIFY(setting != nullptr);
        QCOMPARE(setting->displayName(), u"Log"_s);
        QCOMPARE(setting->defaultValue(), 1000000.0f);
        QCOMPARE(setting->range(), 1000000000.0f - 1000.0f);

        // Unknown settings are ignored
        QTest::ignoreMessage(QtDebugMsg, QRegularExpression(u"not found"_s));
        QCOMPARE(settings.value(u"Unknown"_s), 0.0f);
        QTest::ignoreMessage(QtDebugMsg, QRegularExpression(u"not found"_s));
        settings.setValue(u"Unknown"_s, 1.0f);
        QCOMPARE(spy.count(), 5);
    }

    void simpleLayouts()
    {
        Model m(path(4));
        auto& positions = *m._positions;
        const auto& component = m.component();

        RandomLayout random(component, positions);
        random.setSpread(5.0f);
        QVERIFY(random.execute(true, Layout::Dimensionality::ThreeDee));
        QVERIFY(!random.iterative());

        for(const auto nodeId : component.nodeIds())
        {
            const auto& p = positions.get(nodeId);
            QVERIFY(std::abs(p.x()) <= 5.0f && std::abs(p.y()) <= 5.0f && std::abs(p.z()) <= 5.0f);
        }

        const auto before = positions.get(m.nodeId(u"n1"_s));
        ScalingLayout scaling(component, positions);
        scaling.setScale(3.0f);
        scaling.execute(true, Layout::Dimensionality::ThreeDee);
        QCOMPARE(positions.get(m.nodeId(u"n1"_s)), before * 3.0f);

        CentreingLayout centreing(component, positions);
        centreing.execute(true, Layout::Dimensionality::ThreeDee);
        QVERIFY(positions.centreOfMass(component.nodeIds()).length() < 1e-4f);
    }

    void fastInitialLayout_data()
    {
        QTest::addColumn<QStringList>("edges");

        QTest::newRow("Path") << path(100);
        QTest::newRow("Binary tree") << binaryTree(127);

        QStringList star;
        star.reserve(99);
        for(int i = 1; i < 100; i++)
            star.append(u"n0-n%1"_s.arg(i));
        QTest::newRow("Star") << star;

        // Stars hanging off a path, so non-root nodes with many children
        QStringList stars = path(8);
        for(int i = 0; i < 8; i++)
        {
            for(int j = 0; j < 16; j++)
                stars.append(u"n%1-s%1_%2"_s.arg(i).arg(j));
        }
        QTest::newRow("Stars") << stars;
    }

    void fastInitialLayout()
    {
        QFETCH(const QStringList, edges);

        for(const auto dimensionality : {Layout::Dimensionality::ThreeDee, Layout::Dimensionality::TwoDee})
        {
            Model m(edges);
            auto& positions = *m._positions;
            const auto& component = m.component();

            FastInitialLayout layout(component, positions);
            QVERIFY(layout.execute(true, dimensionality));

            std::vector<QVector3D> placed;
            for(const auto nodeId : component.nodeIds())
            {
                const auto& position = positions.get(nodeId);
                QVERIFY(finite(position));

                if(dimensionality == Layout::Dimensionality::TwoDee)
                    QCOMPARE(position.z(), 0.0f);

                placed.push_back(position);
            }

            const auto meanEdgeLength = m.meanEdgeLength();
            QVERIFY(meanEdgeLength > 0.0f);
            QVERIFY(positions.centreOfMass(component.nodeIds()).length() < 0.1f * meanEdgeLength);

            // No two nodes are in the same place
            for(size_t i = 0; i < placed.size(); i++)
            {
                for(size_t j = i + 1; j < placed.size(); j++)
                    QVERIFY(placed.at(i) != placed.at(j));
            }

            // The same graph is laid out the same way every time
            QVERIFY(layout.execute(true, dimensionality));
            size_t i = 0;
            for(const auto nodeId : component.nodeIds())
                QCOMPARE(positions.get(nodeId), placed.at(i++));
        }
    }

    void fastInitialLayoutFlattensSurfaces_data()
    {
        QTest::addColumn<QStringList>("edges");
        QTest::addColumn<bool>("flat");

        QTest::newRow("Path") << path(1000) << true;
        QTest::newRow("Grid") << lattice({32, 32}) << true;
        QTest::newRow("Lattice") << lattice({20, 20, 20}) << false;
        QTest::newRow("Binary tree") << binaryTree(4095) << false;
    }

    void fastInitialLayoutFlattensSurfaces()
    {
        QFETCH(const QStringList, edges);
        QFETCH(const bool, flat);

        Model m(edges);
        const auto& component = m.component();

        FastInitialLayout layout(component, *m._positions);
        QVERIFY(layout.execute(true, Layout::Dimensionality::ThreeDee));

        float depth = 0.0f;
        for(const auto nodeId : component.nodeIds())
            depth = std::max(depth, std::abs(m._positions->get(nodeId).z()));

        // A flat layout leaves its plane only by its jitter
        const auto relativeDepth = depth / m.meanEdgeLength();
        QVERIFY2((relativeDepth < 0.1f) == flat, qPrintable(QString::number(relativeDepth)));
    }

    void fastInitialLayoutLeavesSmallComponents()
    {
        Model m(path(10));
        auto& positions = *m._positions;
        const auto& component = m.component();

        const QVector3D position(1.0f, 2.0f, 3.0f);
        for(const auto nodeId : component.nodeIds())
            positions.set(nodeId, position);

        FastInitialLayout layout(component, positions);
        QVERIFY(!layout.execute(true, Layout::Dimensionality::ThreeDee));

        for(const auto nodeId : component.nodeIds())
            QCOMPARE(positions.get(nodeId), position);
    }

    void componentLayouts_data()
    {
        QTest::addColumn<QString>("type");
        QTest::addColumn<QList<int>>("sizes");

        const QList<int> various{1, 1, 2, 3, 3, 5, 8, 13, 21, 34, 2, 1, 50, 4, 4, 4, 7, 1, 1, 1};

        // Enough that the circles go all the way round those already placed
        const QList<int> equal(40, 3);

        QList<int> manySmall{60};
        manySmall.reserve(151);
        for(int i = 0; i < 150; i++)
            manySmall.append(1 + ((i * 7) % 5));

        // Sizes that circle packing once laid out with components overlapping
        const QList<int> overlappedSmall{2, 4, 1, 6, 4, 2, 5, 6, 4, 3, 1, 4, 3, 1, 5, 2, 6, 1, 3, 2, 3, 2, 2, 4,
            3, 5, 2, 5, 1, 5, 5, 4, 1, 1, 2, 4, 4, 3, 3, 3, 4, 4, 4, 3, 2, 1, 5, 6};
        const QList<int> overlappedLarge{13, 15, 12, 24, 16, 3, 7, 18, 20, 6, 19, 17, 4, 20, 8, 18, 16, 21, 8, 2,
            8, 1, 20, 16, 9, 7, 13, 13, 19, 6, 4, 7, 24, 8, 1, 18, 13, 17, 12, 15, 22, 3, 20, 8, 2, 15, 19, 16, 19,
            19, 21, 20, 12, 15, 20, 17};

        for(const auto* type : {"CirclePack", "PowerOf2Grid"})
        {
            QTest::addRow("%s, various sizes", type) << QString::fromLatin1(type) << various;
            QTest::addRow("%s, equal sizes", type) << QString::fromLatin1(type) << equal;
            QTest::addRow("%s, many small", type) << QString::fromLatin1(type) << manySmall;
            QTest::addRow("%s, once overlapped, small", type) << QString::fromLatin1(type) << overlappedSmall;
            QTest::addRow("%s, once overlapped, large", type) << QString::fromLatin1(type) << overlappedLarge;
        }
    }

    void componentLayouts()
    {
        QFETCH(const QString, type);
        QFETCH(const QList<int>, sizes);

        QStringList elements;
        elements.reserve(std::accumulate(sizes.begin(), sizes.end(), 0));
        for(qsizetype c = 0; c < sizes.size(); c++)
        {
            const int size = sizes.at(c);
            if(size == 1)
                elements.append(u"c%1n0"_s.arg(c));

            for(int i = 0; i < size - 1; i++)
                elements.append(u"c%1n%2-c%1n%3"_s.arg(c).arg(i).arg(i + 1));
        }

        const Model m(elements);
        const auto& graph = m.graph();
        const auto& componentIds = graph.componentIds();
        QCOMPARE(componentIds.size(), static_cast<size_t>(sizes.size()));

        std::unique_ptr<ComponentLayout> layout;
        if(type == u"CirclePack"_s)
            layout = std::make_unique<CirclePackComponentLayout>();
        else
            layout = std::make_unique<PowerOf2GridComponentLayout>();

        ComponentLayoutData data(graph);
        layout->execute(graph, componentIds, data);

        // The layout starts at 0, 0
        const auto boundingBox = layout->boundingBoxFor(componentIds, data);
        QVERIFY(std::abs(boundingBox.left()) < 1e-3);
        QVERIFY(std::abs(boundingBox.top()) < 1e-3);

        for(const auto componentId : componentIds)
        {
            const auto& circle = data[componentId];
            QVERIFY(std::isfinite(circle.x()) && std::isfinite(circle.y()));
            QVERIFY(circle.radius() > 0.0f);
        }

        // Bigger components get circles at least as big
        for(const auto a : componentIds)
        {
            for(const auto b : componentIds)
            {
                if(graph.componentById(a)->numNodes() > graph.componentById(b)->numNodes())
                    QVERIFY(data[a].radius() >= data[b].radius());
            }
        }

        // No two components overlap
        for(size_t i = 0; i < componentIds.size(); i++)
        {
            for(size_t j = i + 1; j < componentIds.size(); j++)
            {
                const auto& a = data[componentIds.at(i)];
                const auto& b = data[componentIds.at(j)];

                QVERIFY2(a.distanceTo(b) > -1e-2f, qPrintable(u"%1 and %2 overlap by %3"_s
                    .arg(i).arg(j).arg(-a.distanceTo(b))));
            }
        }
    }

    // Picking nodes with a ray from the origin looking along -z: a is on the ray, b is a little to the
    // side of it and nearer the origin, and c is on the ray but behind the origin
    void collision_data()
    {
        QTest::addColumn<float>("bOffset");
        QTest::addColumn<float>("radius");
        QTest::addColumn<QStringList>("inside");
        QTest::addColumn<QString>("nearest");

        // Offsets and radii are in multiples of the size of a node
        QTest::newRow("b touches the ray") << 0.5F << 0.0F << QStringList{u"a"_s, u"b"_s} << u"b"_s;
        QTest::newRow("b misses the ray") << 2.0F << 0.0F << QStringList{u"a"_s} << u"a"_s;
        QTest::newRow("b inside the cylinder") << 3.0F << 2.5F << QStringList{u"a"_s, u"b"_s} << u"b"_s;
        QTest::newRow("b outside the cylinder") << 3.0F << 1.5F << QStringList{u"a"_s} << u"a"_s;
    }

    void collision()
    {
        QFETCH(const float, bOffset);
        QFETCH(const float, radius);
        QFETCH(const QStringList, inside);
        QFETCH(const QString, nearest);

        TestGraphModel model({u"a-b"_s, u"b-c"_s});
        model.applyTransforms({});
        auto& graphModel = model.graphModel();
        graphModel.enableVisualUpdates();
        graphModel.buildVisualisations({});
        graphModel.applyPendingVisualUpdates();

        const auto size = graphModel.nodeVisual(model.nodeId(u"a"_s))._size;
        QVERIFY(size > 0.0F);

        setPositions(model, {{u"a"_s, {0.0F, 0.0F, -10.0F}}, {u"b"_s, {bOffset * size, 0.0F, -5.0F}},
            {u"c"_s, {0.0F, 0.0F, 5.0F}}});

        const QVector3D origin;
        const QVector3D direction(0.0F, 0.0F, -1.0F);
        Collision collision(graphModel, model.graph().componentIdOfNode(model.nodeId(u"a"_s)));

        std::vector<NodeId> nodeIds;
        collision.nodesInsideCylinder(origin, direction, radius * size, nodeIds);
        QCOMPARE(namesOf(model, nodeIds), inside);
        QCOMPARE(model.graphModel().nodeName(collision.nearestNodeInsideCylinder(origin, direction, radius * size)), nearest);

        // A cylinder with no radius is a line
        if(radius <= 0.0F)
        {
            nodeIds.clear();
            collision.nodesIntersectingLine(origin, direction, nodeIds);
            QCOMPARE(namesOf(model, nodeIds), inside);
            QCOMPARE(model.graphModel().nodeName(collision.nearestNodeIntersectingLine(origin, direction)), nearest);
        }

        // a is the closest to the line; c is closer to it, but behind the origin
        QCOMPARE(model.graphModel().nodeName(collision.nodeClosestToLine(origin, direction)), u"a"_s);
    }

    void nodeNearClick()
    {
        TestGraphModel model({u"a-b"_s});
        model.applyTransforms({});
        auto& graphModel = model.graphModel();
        graphModel.enableVisualUpdates();
        graphModel.buildVisualisations({});
        graphModel.applyPendingVisualUpdates();

        // A click at the origin, looking along z; a is on the centre line, and b, nearer
        // the camera, is at the edge of the cone
        setPositions(model, {{u"a"_s, {0.0F, 0.0F, 5.0F}}, {u"b"_s, {1.8F, 0.0F, 4.5F}}});

        // Radius 1 at z = 0, widening to 3 at z = 10
        const ConicalFrustum frustum({{0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, 10.0F}},
            {{1.0F, 0.0F, 0.0F}, {3.0F, 0.0F, 10.0F}});
        const auto componentId = model.graph().componentIdOfNode(model.nodeId(u"a"_s));
        QCOMPARE(namesOf(model, u::vectorFrom(nodeIdsInsideFrustum(graphModel, componentId, frustum))),
            (QStringList{u"a"_s, u"b"_s}));

        // b is nearer, but a is nearer the middle of the cone, by more
        QCOMPARE(graphModel.nodeName(nodeIdInsideFrustumNearestPoint(graphModel, componentId, frustum, {})), u"a"_s);
    }

    // Nodes left unhighlighted, when others are highlighted, can't be picked unless asked for
    void collisionIgnoresUnhighlightedNodes()
    {
        TestGraphModel model({u"a-b"_s, u"b-c"_s});
        model.applyTransforms({});
        auto& graphModel = model.graphModel();
        graphModel.enableVisualUpdates();
        graphModel.buildVisualisations({});

        // Highlighting only affects selected nodes
        SelectionManager selectionManager(graphModel);
        selectionManager.selectNodes(NodeIdSet{model.nodeId(u"a"_s), model.nodeId(u"b"_s), model.nodeId(u"c"_s)});
        graphModel.onSelectionChanged(&selectionManager);
        graphModel.highlightNodes({model.nodeId(u"a"_s)});
        graphModel.applyPendingVisualUpdates();

        QVERIFY(graphModel.nodeVisual(model.nodeId(u"b"_s)).state().test(VisualFlags::Unhighlighted));
        QVERIFY(!graphModel.nodeVisual(model.nodeId(u"a"_s)).state().test(VisualFlags::Unhighlighted));

        setPositions(model, {{u"a"_s, {0.0F, 0.0F, -10.0F}}, {u"b"_s, {0.0F, 0.0F, -5.0F}},
            {u"c"_s, {0.0F, 0.0F, 5.0F}}});

        const QVector3D origin;
        const QVector3D direction(0.0F, 0.0F, -1.0F);
        const auto componentId = model.graph().componentIdOfNode(model.nodeId(u"a"_s));

        Collision collision(graphModel, componentId);
        QCOMPARE(graphModel.nodeName(collision.nearestNodeIntersectingLine(origin, direction)), u"a"_s);

        Collision includingNotFound(graphModel, componentId, true);
        QCOMPARE(graphModel.nodeName(includingNotFound.nearestNodeIntersectingLine(origin, direction)), u"b"_s);
    }

private:
    static void setPositions(TestGraphModel& model, const std::map<QString, QVector3D>& positions)
    {
        NodeLayoutPositions nodePositions(model.graphModel().mutableGraph());
        for(const auto& [name, position] : positions)
            nodePositions.set(model.nodeId(name), position);

        model.graphModel().nodePositions().update(nodePositions);
    }

    static QStringList namesOf(TestGraphModel& model, const std::vector<NodeId>& nodeIds)
    {
        QStringList names;
        names.reserve(static_cast<qsizetype>(nodeIds.size()));
        for(const auto nodeId : nodeIds)
            names.append(model.graphModel().nodeName(nodeId));

        names.sort();
        return names;
    }
};
} // namespace

QTEST_MAIN(TestLayout)
#include "tst_layout.moc"
