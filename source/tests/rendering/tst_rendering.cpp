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

#include "tests/common/rendertest.h"
#include "tests/common/testenvironment.h"

#include "app/ui/qml/Graphia/graphrenderertypes.h"

#include "app/ui/qml/Graphia/Utils/preferences.h"

#include <QDesktopServices>
#include <QElapsedTimer>
#include <QImage>
#include <QLineF>
#include <QObject>
#include <QPainter>
#include <QQuickWindow>
#include <QRectF>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QString>
#include <QTest>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <map>

using namespace Qt::Literals::StringLiterals;

namespace
{
// Stands in for the desktop, which would otherwise be asked to open each screenshot taken
class OpenedUrls : public QObject
{
    Q_OBJECT

public:
    QList<QUrl> _urls;

    Q_INVOKABLE void open(const QUrl& url) { _urls.append(url); }
};

class TestRendering : public RenderTest
{
    Q_OBJECT

    QVariantMap _changedPrefs;

    void setPref(const QString& key, const QVariant& value)
    {
        if(!_changedPrefs.contains(key))
            _changedPrefs.insert(key, u::pref(key));

        u::setPref(key, value);
    }

    void restorePrefs()
    {
        for(const auto& [key, value] : _changedPrefs.asKeyValueRange())
            u::setPref(key, value);

        _changedPrefs.clear();
    }

    QColor background() const { return u::pref(u"visuals/backgroundColor"_s).value<QColor>(); }

    bool isBackground(const QColor& pixel) const { return pixel == background(); }

    // An edge's pixels are neither the background nor any node's colour
    bool isEdge(const QColor& pixel) const
    {
        return !isBackground(pixel) && !showsColour(pixel, Qt::red) && !showsColour(pixel, Qt::green) &&
            !showsColour(pixel, Qt::yellow) && !showsColour(pixel, Qt::blue);
    }

    // How many pixels differ between two grabs, within radius of a point
    static int differences(const QImage& from, const QImage& to, QPointF centre, qreal radius)
    {
        int count = 0;
        const auto dpr = from.devicePixelRatio();

        for(int y = 0; y < from.height(); y++)
        {
            for(int x = 0; x < from.width(); x++)
            {
                const QPointF position(x / dpr, y / dpr);
                if(QLineF(position, centre).length() > radius)
                    continue;

                if(from.pixel(x, y) != to.pixel(x, y))
                    count++;
            }
        }

        return count;
    }

    // Whether a position, in device independent units, is in the part of a grab to compare
    using Compared = std::function<bool(QPointF)>;

    static Compared outsideCircle(QPointF centre, qreal radius)
    {
        return [centre, radius](QPointF position) { return QLineF(position, centre).length() > radius; };
    }

    static Compared outsideRect(const QRectF& rect)
    {
        return [rect](QPointF position) { return !rect.contains(position); };
    }

    // The most that any channel differs by between two grabs
    static int largestDifference(const QImage& from, const QImage& to, const Compared& compared)
    {
        int largest = 0;
        const auto dpr = from.devicePixelRatio();

        for(int y = 0; y < from.height(); y++)
        {
            for(int x = 0; x < from.width(); x++)
            {
                if(!compared(QPointF(x / dpr, y / dpr)))
                    continue;

                const auto a = from.pixel(x, y);
                const auto b = to.pixel(x, y);
                largest = std::max({largest, std::abs(qRed(a) - qRed(b)),
                    std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b))});
            }
        }

        return largest;
    }

    static constexpr int AccumulateAndHandOverMs = 2500;

    // The window once its interim frame has given way to the accumulated one, when it stops drawing frames
    QImage grabAccumulated()
    {
        // Accumulation starts after a pause, which is shorter than this
        const int IdleMs = 500;

        std::atomic_int framesDrawn = 0;
        const QObject context;
        QObject::connect(_window.get(), &QQuickWindow::frameSwapped,
            &context, [&framesDrawn] { framesDrawn++; }, Qt::DirectConnection);

        const bool idle = QTest::qWaitFor([&]
        {
            const int framesDrawnBefore = framesDrawn;
            QTest::qWait(IdleMs);

            // A grab waits for the render thread to finish any frame it is drawing
            _window->grabWindow();
            return framesDrawn == framesDrawnBefore;
        }, Timeout);

        return idle ? grab() : QImage{};
    }

    // The most that any channel differs by at any time while frames are drawn
    // Fading to the accumulated frame can round a channel by one level
    int largestDifferenceWithin(int milliseconds, const QImage& from, const Compared& compared)
    {
        int largest = 0;

        QElapsedTimer timer;
        timer.start();
        while(timer.elapsed() < milliseconds)
        {
            largest = std::max(largest, largestDifference(from, _window->grabWindow(), compared));
            QTest::qWait(1);
        }

        return largest;
    }

    // The labels are drawn in a dark colour against the light background
    static int darkPixels(const QImage& image)
    {
        int count = 0;
        for(int y = 0; y < image.height(); y++)
        {
            for(int x = 0; x < image.width(); x++)
            {
                const auto pixel = image.pixelColor(x, y);
                if(std::max({pixel.redF(), pixel.greenF(), pixel.blueF()}) < 0.3f)
                    count++;
            }
        }

        return count;
    }

    // How many pixels within a rectangle, in device independent units, show an edge
    int edgePixelsWithin(const QImage& image, const QRectF& rectangle) const
    {
        int count = 0;
        const auto dpr = image.devicePixelRatio();

        for(int y = 0; y < image.height(); y++)
        {
            for(int x = 0; x < image.width(); x++)
            {
                if(rectangle.contains(QPointF(x / dpr, y / dpr)) && isEdge(image.pixelColor(x, y)))
                    count++;
            }
        }

        return count;
    }

    // a, b and c in a closed triangle, with c on top and a loop on c
    bool triangleWithALoop()
    {
        const QByteArray graph = R"(graph
[
    node [ id 0 label "a" ]
    node [ id 1 label "b" ]
    node [ id 2 label "c" ]
    edge [ source 0 target 1 ]
    edge [ source 1 target 2 ]
    edge [ source 2 target 0 ]
    edge [ source 2 target 2 ]
]
)";

        return open(graph) &&
            pin({{u"a"_s, {-10.0f, -6.0f, 0.0f}}, {u"b"_s, {10.0f, -6.0f, 0.0f}}, {u"c"_s, {0.0f, 10.0f, 0.0f}}}) &&
            colourTriangle();
    }

    // c in the middle of a cross, with a and b on its upper arms, and a loop on c
    bool crossWithALoop()
    {
        const QByteArray graph = R"(graph
[
    node [ id 0 label "a" ]
    node [ id 1 label "b" ]
    node [ id 2 label "c" ]
    node [ id 3 label "d" ]
    node [ id 4 label "e" ]
    edge [ source 2 target 0 ]
    edge [ source 2 target 1 ]
    edge [ source 2 target 3 ]
    edge [ source 2 target 4 ]
    edge [ source 2 target 2 ]
]
)";

        return open(graph) &&
            pin({{u"a"_s, {-10.0f, 10.0f, 0.0f}}, {u"b"_s, {10.0f, 10.0f, 0.0f}}, {u"c"_s, {0.0f, 0.0f, 0.0f}},
                {u"d"_s, {-10.0f, -10.0f, 0.0f}}, {u"e"_s, {10.0f, -10.0f, 0.0f}}}) &&
            colourTriangle();
    }

    bool removeNodes(const QString& name)
    {
        return execute([&] { _document->update({uR"(RemoveNodes where $NodeName == "%1")"_s.arg(name)}); });
    }

    bool undo()
    {
        return execute([this] { _document->undo(); });
    }

    // Whether the document is busy from when the view is asked to move until its transition ends
    template<typename Fn>
    bool busyWhileMoving(const Fn& move)
    {
        bool transitioned = false;
        bool idleBeforeTransition = false;

        const auto check = [&]
        {
            transitioned = transitioned || _graphDisplay->transitioning();
            idleBeforeTransition = idleBeforeTransition || (!transitioned && !_document->busy());
        };

        const QObject context;
        QObject::connect(_graphDisplay.get(), &GraphDisplay::updatingChanged, &context, check);
        QObject::connect(_graphDisplay.get(), &GraphDisplay::transitioningChanged, &context, check);

        move();
        check();

        return QTest::qWaitFor([&] { return transitioned && !_document->busy(); }, Timeout) && !idleBeforeTransition;
    }

    QImage capture(QSize size, int dpi, bool fillSize, bool transparentBackground)
    {
        OpenedUrls openedUrls;
        QDesktopServices::setUrlHandler(u"file"_s, &openedUrls, "open");
        const auto unsetUrlHandler = qScopeGuard([] { QDesktopServices::unsetUrlHandler(u"file"_s); });

        // Nothing is opened on the desktop
        const auto check = QUrl::fromLocalFile(_dir.filePath(u"check.png"_s));
        QDesktopServices::openUrl(check);
        if(openedUrls._urls != QList{check})
            return {};

        const auto path = QUrl::fromLocalFile(_dir.filePath(u"screenshot.png"_s));
        const bool captured = execute([&]
        {
            _graphDisplay->captureScreenshot(size.width(), size.height(), path.toString(), dpi,
                fillSize, transparentBackground);
        });

        if(!captured || openedUrls._urls != QList{check, path})
            return {};

        return QImage(path.toLocalFile());
    }

private slots:
    void initTestCase()
    {
        TestEnvironment::initialise();
        turnOffAmbientOcclusion();
        recordOpenGLMessages();
        QVERIFY(createApplication());
    }

    void cleanup()
    {
        close();
        restorePrefs();

        QCOMPARE(takeOpenGLMessages(), QStringList{});
    }

    void cleanupTestCase() { destroyApplication(); }

    void nodesAndEdgesAreDrawn()
    {
        QVERIFY(openTriangle());
        QVERIFY(colourTriangle());

        const auto image = grab();
        const auto a = find(image, Qt::red);
        const auto b = find(image, Qt::green);
        const auto c = find(image, Qt::yellow);

        QVERIFY(a._pixels > 100);
        QVERIFY(b._pixels > 100);
        QVERIFY(c._pixels > 100);

        // The view looks along -z with y up, and screen y runs down
        QVERIFY(a._centre.x() < c._centre.x() && c._centre.x() < b._centre.x());
        QVERIFY(c._centre.y() < a._centre.y());
        QVERIFY(std::abs(a._centre.y() - b._centre.y()) < 2.0);

        QVERIFY(isEdge(pixelAt(image, (a._centre + b._centre) / 2.0)));
        QVERIFY(isEdge(pixelAt(image, (b._centre + c._centre) / 2.0)));
        QVERIFY(isBackground(pixelAt(image, (a._centre + c._centre) / 2.0)));

        QVERIFY(isBackground(pixelAt(image, {1.0, 1.0})));
        QVERIFY(isBackground(pixelAt(image, {Width - 2.0, Height - 2.0})));
    }

    void colourVisualisation()
    {
        QVERIFY(openTriangle());

        auto image = grab();
        QVERIFY(find(image, Qt::blue)._pixels > 300);
        QCOMPARE(find(image, Qt::red)._pixels, 0);

        QVERIFY(colourTriangle());

        image = grab();
        QCOMPARE(find(image, Qt::blue)._pixels, 0);
        QVERIFY(find(image, Qt::red)._pixels > 100);
        QVERIFY(find(image, Qt::green)._pixels > 100);
        QVERIFY(find(image, Qt::yellow)._pixels > 100);

        QVERIFY(changeVisuals([this]
        {
            _document->removeVisualisation(0);
            _document->update();
        }));

        image = grab();
        QVERIFY(find(image, Qt::blue)._pixels > 300);
        QCOMPARE(find(image, Qt::red)._pixels, 0);
    }

    void selectionOutline()
    {
        // Selected nodes are otherwise labelled
        setPref(u"visuals/showNodeText"_s, static_cast<int>(TextState::Off));

        QVERIFY(openTriangle());
        QVERIFY(colourTriangle());

        const auto unselected = grab();
        const auto a = find(unselected, Qt::red);
        const auto b = find(unselected, Qt::green);

        QVERIFY(changeVisuals([this] { _document->selectNodes({nodeId(u"b"_s)}); }));
        const auto selected = grab();

        QCOMPARE(differences(unselected, selected, a._centre, a._radius * 1.5), 0);
        QVERIFY(differences(unselected, selected, b._centre, b._radius * 1.5) > 20);
    }

    void selectionLeavesTheRestAccumulated_data()
    {
        QTest::addColumn<int>("showNodeText");

        QTest::newRow("unlabelled") << static_cast<int>(TextState::Off);
        QTest::newRow("labelled") << static_cast<int>(TextState::Selected);
    }

    void selectionLeavesTheRestAccumulated()
    {
        QFETCH(const int, showNodeText);
        setPref(u"visuals/showNodeText"_s, showNodeText);

        QVERIFY(openTriangle());
        QVERIFY(colourTriangle());

        const auto interim = grab();
        const auto b = find(interim, Qt::green);
        const auto aroundNode = b._radius * 1.5;
        const auto aroundLabel = b._radius * 4.0;

        setPref(u"visuals/improveStaticImages"_s, true);
        const auto unselected = grabAccumulated();
        QVERIFY(largestDifference(interim, unselected, outsideCircle(b._centre, aroundLabel)) > 10);

        QVERIFY(changeVisuals([this] { _document->selectNodes({nodeId(u"b"_s)}); }));
        const auto whileSelected = largestDifferenceWithin(AccumulateAndHandOverMs, unselected,
            outsideCircle(b._centre, aroundLabel));
        QVERIFY2(whileSelected <= 1, qPrintable(QString::number(whileSelected)));
        QVERIFY(largestDifference(unselected, grab(), [](QPointF) { return true; }) > 10);

        // The label must go at once
        QVERIFY(changeVisuals([this] { _document->selectNone(); }));
        const auto onceDeselected = largestDifferenceWithin(AccumulateAndHandOverMs, unselected,
            outsideCircle(b._centre, aroundNode));
        QVERIFY2(onceDeselected <= 1, qPrintable(QString::number(onceDeselected)));

        const auto afterwards = largestDifference(unselected, grabAccumulated(), [](QPointF) { return true; });
        QVERIFY2(afterwards <= 1, qPrintable(QString::number(afterwards)));
    }

    void selectionRectangleLeavesTheRestAccumulated()
    {
        setPref(u"visuals/showNodeText"_s, static_cast<int>(TextState::Off));
        setPref(u"visuals/showEdgeText"_s, static_cast<int>(TextState::Off));

        QVERIFY(openTriangle());
        QVERIFY(colourTriangle());

        const auto interim = grab();
        const auto b = find(interim, Qt::green);

        setPref(u"visuals/improveStaticImages"_s, true);
        const auto unselected = grabAccumulated();
        QVERIFY(largestDifference(interim, unselected, outsideCircle(b._centre, b._radius * 1.3)) > 10);

        const auto reach = QPointF(b._radius, b._radius) * 1.5;
        const auto from = (b._centre - reach).toPoint();
        const auto around = (b._centre + reach).toPoint();
        const auto part = b._centre.toPoint();

        const auto dragTo = [&](QPoint to)
        {
            const auto before = _window->grabWindow();
            QTest::mouseEvent(QTest::MouseMove, _window.get(), Qt::NoButton, Qt::ShiftModifier, to);

            return QTest::qWaitFor([&]
            {
                return largestDifference(before, _window->grabWindow(), [](QPointF) { return true; }) > 10;
            }, Timeout);
        };

        const auto largestDifferenceOutsideRectTo = [&](QPoint to)
        {
            const qreal outline = 3.0;
            return largestDifferenceWithin(300, unselected,
                outsideRect(QRectF(from, to).adjusted(-outline, -outline, outline, outline)));
        };

        QTest::mousePress(_window.get(), Qt::LeftButton, Qt::ShiftModifier, from);

        QVERIFY(dragTo(around));
        QVERIFY(pixelAt(_window->grabWindow(), b._centre) != pixelAt(unselected, b._centre));
        auto largest = largestDifferenceOutsideRectTo(around);
        QVERIFY2(largest <= 1, qPrintable(QString::number(largest)));

        // This redraws the graph but its edges have no text so it looks the same
        setPref(u"visuals/showEdgeText"_s, static_cast<int>(TextState::All));
        largest = largestDifferenceOutsideRectTo(around);
        QVERIFY2(largest <= 1, qPrintable(QString::number(largest)));

        // What the rectangle no longer covers must be as it was
        QVERIFY(dragTo(part));
        largest = largestDifferenceOutsideRectTo(part);
        QVERIFY2(largest <= 1, qPrintable(QString::number(largest)));

        QVERIFY(dragTo(around));
        QVERIFY(changeVisuals([&]
        {
            QTest::mouseRelease(_window.get(), Qt::LeftButton, Qt::ShiftModifier, around);
        }));

        // Nothing of the rectangle may stay behind around the node that it selected
        largest = largestDifferenceWithin(AccumulateAndHandOverMs, unselected,
            outsideCircle(b._centre, b._radius * 1.3));
        QVERIFY2(largest <= 1, qPrintable(QString::number(largest)));
        QVERIFY(differences(unselected, grab(), b._centre, b._radius * 1.3) > 20);
    }

    void filteredNodesAreNotDrawn()
    {
        QVERIFY(openTriangle());
        QVERIFY(colourTriangle());
        QVERIFY(find(grab(), Qt::yellow)._pixels > 100);

        QVERIFY(execute([this] { _document->update({uR"(RemoveNodes where $NodeName == "c")"_s}); }));

        const auto image = grab();
        QCOMPARE(find(image, Qt::yellow)._pixels, 0);
        QVERIFY(find(image, Qt::red)._pixels > 100);
        QVERIFY(find(image, Qt::green)._pixels > 100);
    }

    void overviewDrawsEveryComponent()
    {
        const QByteArray components = R"(graph
[
    node [ id 0 label "a" ]
    node [ id 1 label "b" ]
    node [ id 2 label "c" ]
    node [ id 3 label "d" ]
    node [ id 4 label "e" ]
    edge [ source 0 target 1 ]
    edge [ source 2 target 3 ]
]
)";

        QVERIFY(open(components));
        QVERIFY(pin({{u"a"_s, {-5.0f, 0.0f, 0.0f}}, {u"b"_s, {5.0f, 0.0f, 0.0f}},
            {u"c"_s, {-5.0f, 0.0f, 0.0f}}, {u"d"_s, {5.0f, 0.0f, 0.0f}}, {u"e"_s, {}}}));
        QVERIFY(colour({{u"a"_s, Qt::red}, {u"c"_s, Qt::green}, {u"e"_s, Qt::yellow}}));

        if(!inOverviewMode())
            _document->switchToOverviewMode();

        QVERIFY(QTest::qWaitFor([this] { return inOverviewMode(); }, Timeout));

        const auto image = grab();
        const auto a = find(image, Qt::red);
        const auto c = find(image, Qt::green);
        const auto e = find(image, Qt::yellow);

        QVERIFY(a._pixels > 20);
        QVERIFY(c._pixels > 20);
        QVERIFY(e._pixels > 20);

        // Each in a place of its own
        QVERIFY(QLineF(a._centre, c._centre).length() > a._radius);
        QVERIFY(QLineF(a._centre, e._centre).length() > a._radius);
        QVERIFY(QLineF(c._centre, e._centre).length() > c._radius);
    }

    void settings_data()
    {
        QTest::addColumn<QVariantMap>("prefs");
        QTest::addColumn<int>("projection");

        const int unchanged = static_cast<int>(Projection::Unset);

        QTest::newRow("defaults") << QVariantMap{{u"visuals/ambientOcclusion"_s,
            static_cast<int>(AmbientOcclusionMode::SmoothShadingOnly)}} << unchanged;
        QTest::newRow("no ambient occlusion") << QVariantMap{{u"visuals/ambientOcclusion"_s,
            static_cast<int>(AmbientOcclusionMode::Off)}} << unchanged;
        QTest::newRow("ambient occlusion") << QVariantMap{{u"visuals/ambientOcclusion"_s,
            static_cast<int>(AmbientOcclusionMode::On)}} << unchanged;
        QTest::newRow("no antialiasing") << QVariantMap{{u"visuals/enableAntialiasing"_s, false}} << unchanged;
        QTest::newRow("orthographic") << QVariantMap{} << static_cast<int>(Projection::Orthographic);
        QTest::newRow("2D") << QVariantMap{} << static_cast<int>(Projection::TwoDee);
    }

    void settings()
    {
        QFETCH(const QVariantMap, prefs);
        QFETCH(const int, projection);

        for(const auto& [key, value] : prefs.asKeyValueRange())
            setPref(key, value);

        QVERIFY(openTriangle());
        QVERIFY(colourTriangle());

        if(projection != static_cast<int>(Projection::Unset))
            _document->setProjection(projection);

        const auto image = grab();
        const auto a = find(image, Qt::red);
        const auto b = find(image, Qt::green);
        QVERIFY(a._pixels > 100);
        QVERIFY(b._pixels > 100);
        QVERIFY(find(image, Qt::yellow)._pixels > 100);

        // The edges are white, so their shading leaves the middle of one bright
        const auto edge = pixelAt(image, (a._centre + b._centre) / 2.0);
        QVERIFY2(edge.valueF() > 0.5f, qPrintable(edge.name()));
    }

    void screenshot_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<int>("dpi");
        QTest::addColumn<bool>("fillSize");

        QTest::newRow("window's aspect") << QSize(800, 600) << 72 << false;
        QTest::newRow("taller, fitted") << QSize(800, 800) << 300 << false;
        QTest::newRow("taller, filled") << QSize(800, 800) << 96 << true;
        QTest::newRow("two tiles wide") << QSize(1100, 825) << 72 << false;
    }

    void screenshot()
    {
        QFETCH(const QSize, size);
        QFETCH(const int, dpi);
        QFETCH(const bool, fillSize);

        QVERIFY(openTriangle());
        QVERIFY(colourTriangle());
        grab();

        const auto image = capture(size, dpi, fillSize, false);
        QCOMPARE(image.size(), size);
        QCOMPARE(image.dotsPerMeterX(), static_cast<int>(dpi * 39.3700787));

        QVERIFY(find(image, Qt::red)._pixels > 100);
        QVERIFY(find(image, Qt::green)._pixels > 100);
        QVERIFY(find(image, Qt::yellow)._pixels > 100);

        // Fitting the window's shape into a taller picture leaves bands of background above and below
        const bool banded = !fillSize && size.width() * Height < size.height() * Width;
        if(banded)
        {
            const int bandHeight = (size.height() - (size.width() * Height / Width)) / 2;
            for(int x = 0; x < size.width(); x++)
            {
                QVERIFY(isBackground(image.pixelColor(x, 0)));
                QVERIFY(isBackground(image.pixelColor(x, bandHeight - 1)));
            }
        }
    }

    void transparentScreenshot_data()
    {
        QTest::addColumn<Shading>("shading");

        QTest::newRow("smooth") << Shading::Smooth;
        QTest::newRow("flat") << Shading::Flat;
    }

    void transparentScreenshot()
    {
        QFETCH(const Shading, shading);

        QVERIFY(openTriangle());
        QVERIFY(colourTriangle());
        _graphDisplay->setShading3D(shading);
        grab();

        // Taller than the window, so there are bands above and below
        const QSize size(800, 800);
        const auto opaque = capture(size, 72, false, false);
        const auto transparent = capture(size, 72, false, true);
        QCOMPARE(opaque.size(), size);
        QCOMPARE(transparent.size(), size);

        const auto a = find(opaque, Qt::red);
        const auto c = find(opaque, Qt::yellow);
        QVERIFY(a._pixels > 100);
        QVERIFY(c._pixels > 100);

        QCOMPARE(pixelAt(transparent, a._centre).alpha(), 255);
        QCOMPARE(pixelAt(transparent, (a._centre + c._centre) / 2.0).alpha(), 0);
        QCOMPARE(transparent.pixelColor(0, 0).alpha(), 0);

        auto overBackground = QImage(size, QImage::Format_RGB32);
        overBackground.fill(background());
        QPainter(&overBackground).drawImage(0, 0, transparent);

        // Averaging the accumulated samples rounds each of them
        const auto largest = largestDifference(opaque, overBackground, [](QPointF) { return true; });
        QVERIFY2(largest <= 4, qPrintable(QString::number(largest)));
    }

    void labels()
    {
        setPref(u"visuals/showNodeText"_s, static_cast<int>(TextState::Off));

        QVERIFY(openTriangle());
        QVERIFY(colourTriangle());

        const auto hidden = grab();
        const auto a = find(hidden, Qt::red);
        const auto b = find(hidden, Qt::green);
        const auto c = find(hidden, Qt::yellow);

        QVERIFY(changeVisuals([this] { setPref(u"visuals/showNodeText"_s, static_cast<int>(TextState::All)); }));
        const auto shown = grab();

        QVERIFY(darkPixels(shown) > darkPixels(hidden) + 100);

        // Each label is to the right of its node
        for(const auto& patch : {a, b, c})
        {
            const auto right = patch._centre + QPointF(patch._radius * 2.0, 0.0);
            QVERIFY(differences(hidden, shown, right, patch._radius) > 5);
        }

        QVERIFY(changeVisuals([this] { setPref(u"visuals/showNodeText"_s, static_cast<int>(TextState::Off)); }));
        QCOMPARE(grab(), hidden);
    }

    void illegibleLabelsAreShownOrHidden()
    {
        setPref(u"visuals/showNodeText"_s, static_cast<int>(TextState::Off));

        QVERIFY(openTriangle());
        QVERIFY(colourTriangle());
        const auto unlabelled = grab();

        // Whether text is legible depends on its height in device pixels
        const auto illegibleTextSize = 2.0 / _window->devicePixelRatio();
        QVERIFY(changeVisuals([&] { setPref(u"visuals/textSize"_s, illegibleTextSize); }));
        QVERIFY(changeVisuals([this] { setPref(u"visuals/showNodeText"_s, static_cast<int>(TextState::All)); }));
        QCOMPARE(grab(), unlabelled);

        QVERIFY(changeVisuals([this] { setPref(u"visuals/showIllegibleText"_s, true); }));
        const auto labelled = grab();

        // Each label is to the right of its node
        for(const auto& colour : {Qt::red, Qt::green, Qt::yellow})
        {
            const auto node = find(unlabelled, colour);
            const auto right = node._centre + QPointF(node._radius * 1.5, 0.0);
            QVERIFY(differences(unlabelled, labelled, right, node._radius) > 0);
        }

        QVERIFY(changeVisuals([this] { setPref(u"visuals/showIllegibleText"_s, false); }));
        QCOMPARE(grab(), unlabelled);
    }

    // A selection rebuilds only the nodes, so a preference that changes the edges must still reach them
    void edgeTypeAfterASelection()
    {
        setPref(u"visuals/showNodeText"_s, static_cast<int>(TextState::Off));
        setPref(u"visuals/edgeVisualType"_s, static_cast<int>(EdgeVisualType::Cylinder));

        const QByteArray directedTriangle = R"(graph
[
    directed 1
    node [ id 0 label "a" ]
    node [ id 1 label "b" ]
    node [ id 2 label "c" ]
    edge [ source 0 target 1 ]
    edge [ source 1 target 2 ]
]
)";

        QVERIFY(open(directedTriangle));
        QVERIFY(pin({{u"a"_s, {-10.0f, -6.0f, 0.0f}}, {u"b"_s, {10.0f, -6.0f, 0.0f}}, {u"c"_s, {0.0f, 10.0f, 0.0f}}}));
        QVERIFY(colourTriangle());

        QVERIFY(changeVisuals([this] { _document->selectNodes({nodeId(u"a"_s)}); }));
        const auto cylinders = grab();

        QVERIFY(changeVisuals([this] { setPref(u"visuals/edgeVisualType"_s, static_cast<int>(EdgeVisualType::Arrow)); }));
        const auto arrows = grab();

        const QPointF centre(Width / 2.0, Height / 2.0);
        QVERIFY(differences(cylinders, arrows, centre, Width) > 20);
    }

    // Which edges are selected is drawn only in their text, which a selection must show
    void edgeLabelsOfASelection()
    {
        setPref(u"visuals/showNodeText"_s, static_cast<int>(TextState::Off));
        setPref(u"visuals/showEdgeText"_s, static_cast<int>(TextState::Selected));

        QVERIFY(openTriangle());
        QVERIFY(colourTriangle());
        QVERIFY(changeVisuals([this] { _document->update({}, {u"EdgeMultiplicity Text"_s}); }));

        // Selecting one node then another would rebuild only the nodes, but for the edge's text
        QVERIFY(changeVisuals([this] { _document->selectNodes({nodeId(u"c"_s)}); }));
        const auto unselected = grab();
        const auto a = find(unselected, Qt::red);
        const auto b = find(unselected, Qt::green);

        QVERIFY(changeVisuals([this] { _document->selectNodes({nodeId(u"a"_s)}); }));
        const auto selected = grab();

        // a and b are joined by an edge, whose label is about its middle
        const auto middle = (a._centre + b._centre) / 2.0;
        QVERIFY(differences(unselected, selected, middle, QLineF(a._centre, b._centre).length() / 4.0) > 5);
    }

    void splittingTheComponentShowsTheOverview()
    {
        QVERIFY(openTriangle());
        QVERIFY(colourTriangle());
        QVERIFY(!inOverviewMode());

        QVERIFY(removeNodes(u"b"_s));
        QVERIFY(QTest::qWaitFor([this] { return inOverviewMode(); }, Timeout));
        const auto image = grab();
        QVERIFY(draws(image, {Qt::red, Qt::yellow}, 20));
        QCOMPARE(find(image, Qt::green)._pixels, 0);

        // Merged back into one component, the overview has nothing to show
        QVERIFY(undo());
        QVERIFY(QTest::qWaitFor([this] { return !inOverviewMode(); }, Timeout));
        QVERIFY(draws(grab(), {Qt::red, Qt::green, Qt::yellow}, 100));
    }

    void splitsAndMergesInTheOverview()
    {
        QVERIFY(openTriangleAndSingleton());
        QVERIFY(inOverviewMode());

        QVERIFY(removeNodes(u"b"_s));
        auto image = grab();
        QVERIFY(inOverviewMode());
        QVERIFY(draws(image, {Qt::red, Qt::yellow, Qt::magenta}, 20));
        QCOMPARE(find(image, Qt::green)._pixels, 0);

        const auto a = find(image, Qt::red);
        QVERIFY(QLineF(a._centre, find(image, Qt::yellow)._centre).length() > a._radius * 2.0);

        QVERIFY(undo());
        image = grab();
        QVERIFY(inOverviewMode());
        QVERIFY(draws(image, {Qt::red, Qt::green, Qt::yellow, Qt::magenta}, 20));
    }

    void removingTheComponentInView()
    {
        QVERIFY(openTriangleAndSingleton());

        _document->moveFocusToNode(nodeId(u"d"_s));
        QVERIFY(QTest::qWaitFor([this] { return !inOverviewMode(); }, Timeout));
        auto image = grab();
        QVERIFY(find(image, Qt::magenta)._pixels > 100);
        QCOMPARE(find(image, Qt::red)._pixels, 0);

        QVERIFY(removeNodes(u"d"_s));
        image = grab();
        QVERIFY(!inOverviewMode());
        QCOMPARE(find(image, Qt::magenta)._pixels, 0);
        QVERIFY(draws(image, {Qt::red, Qt::green, Qt::yellow}, 100));
    }

    void removingAComponentFromTheOverview()
    {
        QVERIFY(openTriangleAndSingleton());
        QVERIFY(inOverviewMode());

        // Only one component is left, so the overview gives way to it
        QVERIFY(removeNodes(u"d"_s));
        QVERIFY(QTest::qWaitFor([this] { return !inOverviewMode(); }, Timeout));
        const auto image = grab();
        QCOMPARE(find(image, Qt::magenta)._pixels, 0);
        QVERIFY(draws(image, {Qt::red, Qt::green, Qt::yellow}, 100));
    }

    void removingTheFocusedNode()
    {
        QVERIFY(openTriangle());
        QVERIFY(colourTriangle());

        _document->moveFocusToNode(nodeId(u"c"_s));
        QVERIFY(QTest::qWaitFor([this] { return !viewIsReset(); }, Timeout));
        grab();

        // The focus moves to the middle of what is left
        QVERIFY(removeNodes(u"c"_s));
        const auto image = grab();
        const auto a = find(image, Qt::red);
        const auto b = find(image, Qt::green);
        QVERIFY(a._pixels > 100 && b._pixels > 100);
        QVERIFY(QLineF((a._centre + b._centre) / 2.0, QPointF(Width / 2.0, Height / 2.0)).length() < 3.0);
    }

    void projectionInTheOverview()
    {
        QVERIFY(openTriangleAndSingleton());
        const auto perspective = grab();

        _document->setProjection(static_cast<int>(Projection::TwoDee));
        const auto twoDee = grab();
        QVERIFY(twoDee != perspective);
        QVERIFY(draws(twoDee, {Qt::red, Qt::green, Qt::yellow, Qt::magenta}, 20));
    }

    void projectionWhenTheViewIsMoved()
    {
        QVERIFY(openTriangle());
        QVERIFY(colourTriangle());

        _document->moveFocusToNode(nodeId(u"c"_s));
        QVERIFY(QTest::qWaitFor([this] { return !viewIsReset(); }, Timeout));
        grab();

        // The view is reset before the projection changes
        _document->setProjection(static_cast<int>(Projection::Orthographic));
        QVERIFY(QTest::qWaitFor([this] { return viewIsReset(); }, Timeout));
        QVERIFY(draws(grab(), {Qt::red, Qt::green, Qt::yellow}, 100));
    }

    void busyWhileTheViewIsMoved()
    {
        const QByteArray graph = R"(graph
[
    node [ id 0 label "a" ]
    node [ id 1 label "b" ]
    node [ id 2 label "c" ]
    node [ id 3 label "d" ]
    edge [ source 0 target 1 ]
]
)";

        QVERIFY(open(graph));
        QVERIFY(QTest::qWaitFor([this] { return inOverviewMode(); }, Timeout));

        QVERIFY(busyWhileMoving([this] { _document->moveFocusToNodes({nodeId(u"c"_s), nodeId(u"d"_s)}); }));
        QVERIFY(busyWhileMoving([this] { _document->setProjection(static_cast<int>(Projection::TwoDee)); }));
        QVERIFY(busyWhileMoving([this] { _document->gotoNextComponent(); }));
        QVERIFY(QTest::qWaitFor([this] { return !inOverviewMode(); }, Timeout));

        QVERIFY(busyWhileMoving([this] { _document->gotoNextComponent(); }));
        QVERIFY(busyWhileMoving([this] { _document->setProjection(static_cast<int>(Projection::Perspective)); }));
        QVERIFY(busyWhileMoving([this] { _document->moveFocusToNode(nodeId(u"a"_s)); }));
        QVERIFY(busyWhileMoving([this] { _document->resetView(); }));
        QVERIFY(busyWhileMoving([this] { _document->switchToOverviewMode(); }));
        QVERIFY(QTest::qWaitFor([this] { return inOverviewMode(); }, Timeout));
    }

    void editAsTheViewIsMoved()
    {
        QVERIFY(openTriangleAndSingleton());
        QVERIFY(inOverviewMode());

        _document->gotoNextComponent();
        _document->update({uR"(RemoveNodes where $NodeName == "d")"_s});

        QVERIFY(QTest::qWaitFor([this] { return !inOverviewMode(); }, Timeout));
        QVERIFY(waitForCommands());
        QCOMPARE(nodeNames(), (QStringList{u"a"_s, u"b"_s, u"c"_s, u"d"_s}));
        QVERIFY(draws(grab(), {Qt::red, Qt::green, Qt::yellow}, 100));
    }

    // As when a node is double clicked in a table while a command is running
    void viewMovedAsTheGraphChanges()
    {
        QVERIFY(openTriangleAndSingleton());
        const auto d = nodeId(u"d"_s);

        // The renderer draws a frame before the graph changes
        std::atomic_bool frameDrawn = false;
        const QObject context;
        QObject::connect(&graph(), &Graph::graphWillChange, &context,
            [&frameDrawn] { frameDrawn.wait(false); }, Qt::DirectConnection);

        _document->update({uR"(RemoveNodes where $NodeName == "d")"_s});
        _document->moveFocusToNode(d);
        _window->grabWindow();
        frameDrawn = true;
        frameDrawn.notify_all();
        QVERIFY(waitForCommands());
        QVERIFY(draws(grab(), {Qt::red, Qt::green, Qt::yellow}, 20));

        _document->undo();
        _document->moveFocusToNode(d);
        QVERIFY(waitForCommands());
        QVERIFY(draws(grab(), {Qt::magenta}, 100));
    }

    void nodeSizeInTheOverview()
    {
        QVERIFY(openTriangleAndSingleton());
        const auto before = find(grab(), Qt::red);

        QVERIFY(changeVisuals([this] { _document->setNodeSize(0.6f); }));
        QVERIFY(find(grab(), Qt::red)._pixels > before._pixels * 1.5);
    }

    void loops_data()
    {
        QTest::addColumn<float>("edgeSize");
        QTest::addColumn<int>("projection");

        // Their tubes are about 1, 3 and 9 pixels wide
        const int unchanged = static_cast<int>(Projection::Unset);
        QTest::newRow("splatted") << 0.0f << unchanged;
        QTest::newRow("traced, splatted at its boundaries") << 0.025f << unchanged;
        QTest::newRow("traced") << 0.1f << unchanged;
        QTest::newRow("orthographic") << 0.1f << static_cast<int>(Projection::Orthographic);
        QTest::newRow("2D") << 0.1f << static_cast<int>(Projection::TwoDee);
    }

    void loops()
    {
        QFETCH(const float, edgeSize);
        QFETCH(const int, projection);

        QVERIFY(triangleWithALoop());
        QVERIFY(changeVisuals([&] { _document->setEdgeSize(edgeSize); }));

        if(projection != static_cast<int>(Projection::Unset))
            _document->setProjection(projection);

        const auto image = grab();
        const auto c = find(image, Qt::yellow);
        QVERIFY(c._pixels > 100);

        // The loop leaves c upwards, away from a and b, so shows above c and not beside it
        const auto r = c._radius;
        const auto x = c._centre.x();
        const auto y = c._centre.y();
        const int above = edgePixelsWithin(image, {x - (r * 1.5), y - (r * 3.0), r * 3.0, r * 1.5});
        const int left = edgePixelsWithin(image, {x - (r * 4.0), y - r, r * 2.0, r});
        const int right = edgePixelsWithin(image, {x + (r * 2.0), y - r, r * 2.0, r});

        // At least as many pixels as a tube one pixel wide and as long as c's radius
        QVERIFY2(above > r, qPrintable(QString::number(above)));
        QCOMPARE(left, 0);
        QCOMPARE(right, 0);

        // The view frames the loop too, so it isn't cut off by the top of the window
        QCOMPARE(edgePixelsWithin(image, {x - (r * 2.0), 0.0, r * 4.0, 1.0}), 0);
    }

    void loopsAreShownOrHidden_data()
    {
        QTest::addColumn<float>("edgeSize");

        QTest::newRow("splatted") << 0.0f;
        QTest::newRow("traced") << 0.1f;
    }

    void loopsAreShownOrHidden()
    {
        QFETCH(const float, edgeSize);

        QVERIFY(triangleWithALoop());
        QVERIFY(changeVisuals([&] { _document->setEdgeSize(edgeSize); }));

        const auto shown = grab();
        const auto a = find(shown, Qt::red);
        const auto b = find(shown, Qt::green);
        const auto c = find(shown, Qt::yellow);
        QVERIFY(c._pixels > 100);

        const auto r = c._radius;
        const QRectF aboveC(c._centre.x() - (r * 1.5), c._centre.y() - (r * 3.0), r * 3.0, r * 1.5);
        const auto betweenAAndB = (a._centre + b._centre) / 2.0;
        const QRectF acrossAB(betweenAAndB.x() - r, betweenAAndB.y() - r, r * 2.0, r * 2.0);

        QVERIFY(edgePixelsWithin(shown, aboveC) > 0);
        QVERIFY(edgePixelsWithin(shown, acrossAB) > 0);

        QVERIFY(changeVisuals([this] { setPref(u"visuals/showLoopEdges"_s, false); }));
        const auto hidden = grab();
        QCOMPARE(edgePixelsWithin(hidden, aboveC), 0);
        QCOMPARE(edgePixelsWithin(hidden, acrossAB), edgePixelsWithin(shown, acrossAB));

        QVERIFY(changeVisuals([this] { setPref(u"visuals/showLoopEdges"_s, true); }));
        QCOMPARE(edgePixelsWithin(grab(), aboveC), edgePixelsWithin(shown, aboveC));
    }

    void loopsStandClearOfEdgesInTheWay_data()
    {
        QTest::addColumn<int>("projection");
        QTest::addColumn<bool>("facingFront");

        QTest::newRow("perspective") << static_cast<int>(Projection::Unset) << false;
        QTest::newRow("2D") << static_cast<int>(Projection::TwoDee) << true;
    }

    void loopsStandClearOfEdgesInTheWay()
    {
        QFETCH(const int, projection);
        QFETCH(const bool, facingFront);

        QVERIFY(crossWithALoop());
        QVERIFY(changeVisuals([&] { _document->setEdgeSize(0.1f); }));
        grab();

        if(projection != static_cast<int>(Projection::Unset))
            _document->setProjection(projection);

        const auto image = grab();
        const auto c = find(image, Qt::yellow);
        QVERIFY(c._pixels > 100);

        // The loop leaves c upwards, between the edges to a and b
        // A ring facing the front would cross them, so it stands edge on, except in 2D
        const auto r = c._radius;
        const auto x = c._centre.x();
        const auto y = c._centre.y();
        const int above = edgePixelsWithin(image, {x - (r * 0.25), y - (r * 2.0), r * 0.5, r * 0.6});
        const int beside = edgePixelsWithin(image, {x - (r * 0.8), y - (r * 1.8), r * 0.4, r * 0.3});

        QVERIFY(above > 0);

        if(facingFront)
            QVERIFY(beside > 0);
        else
            QCOMPARE(beside, 0);
    }

    void minimumComponentRadius()
    {
        QVERIFY(openTriangleAndSingleton());
        const auto before = find(grab(), Qt::magenta);

        // A component's radius is in proportion to its number of nodes, which makes d's a third of the triangle's
        QVERIFY(execute([this] { setPref(u"visuals/minimumComponentRadius"_s, 100.0); }));
        const auto after = grab();
        QVERIFY(find(after, Qt::magenta)._pixels > before._pixels * 1.5);
        QVERIFY(draws(after, {Qt::red, Qt::green, Qt::yellow}, 20));
    }
};
} // namespace

QTEST_MAIN(TestRendering)
#include "tst_rendering.moc"
