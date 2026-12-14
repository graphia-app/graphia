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

#include "app/ui/qml/Graphia/application.h"
#include "app/ui/selectionmanager.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QImage>
#include <QMutex>
#include <QMutexLocker>
#include <QPoint>
#include <QPointingDevice>
#include <QSurfaceFormat>
#include <QTest>
#include <QUrl>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <limits>
#include <numbers>
#include <print>
#include <functional>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

using namespace Qt::Literals::StringLiterals;

namespace
{
// Times the frames drawn while a large graph, named by GRAPHIA_BENCHMARK_FILE, is interacted with
class TestRenderPerformance : public RenderTest
{
    Q_OBJECT

    std::atomic<int> _framesSwapped{0};
    QElapsedTimer _clock;

    // The render thread adds to these as the test thread reads them
    QMutex _timesMutex;
    std::vector<qint64> _swapTimes; // In ns

    // When each input was sent and each part of each frame happened
    struct TraceEvent
    {
        char _what;
        qint64 _ns;
    };

    std::atomic<bool> _tracing = false;
    std::vector<TraceEvent> _trace;

    void trace(char what)
    {
        if(!_tracing)
            return;

        const QMutexLocker locker(&_timesMutex);
        _trace.push_back({._what = what, ._ns = _clock.nsecsElapsed()});
    }

    std::vector<TraceEvent> takeTrace()
    {
        const QMutexLocker locker(&_timesMutex);
        return std::exchange(_trace, {});
    }

    // A line per frame, in ms: the gap from the last swap to synchronising,
    // then how long synchronising, rendering and swapping each took
    void printTrace(const std::vector<TraceEvent>& traced, size_t maxFrames)
    {
        std::println("frame trace (ms):   since-swap  sync  render  swap   interval  inputs      at  (epoch {:.3f})",
            (static_cast<double>(QDateTime::currentMSecsSinceEpoch()) / 1000.0) -
            (static_cast<double>(_clock.nsecsElapsed() - (traced.empty() ? 0 : traced.front()._ns)) / 1e9));
        const auto traceStart = traced.empty() ? 0 : traced.front()._ns;

        qint64 lastSwap = -1;
        qint64 syncStart = -1;
        qint64 renderStart = -1;
        qint64 renderEnd = -1;
        int inputs = 0;
        size_t frames = 0;
        std::string events;

        for(const auto& [what, ns] : traced)
        {
            events += what;
            switch(what)
            {
            case 'i': inputs++; break;
            case 's': syncStart = ns; break;
            case 'r': renderStart = ns; break;
            case 'a': renderEnd = ns; break;
            case 'w':
                if(lastSwap >= 0 && syncStart >= 0 && renderStart >= 0 && renderEnd >= 0 && frames < maxFrames)
                {
                    std::println("                    {:8.1f} {:6.1f} {:7.1f} {:6.1f} {:9.1f}  {}  {:8.1f}  {}",
                        static_cast<double>(syncStart - lastSwap) / 1e6,
                        static_cast<double>(renderStart - syncStart) / 1e6,
                        static_cast<double>(renderEnd - renderStart) / 1e6,
                        static_cast<double>(ns - renderEnd) / 1e6,
                        static_cast<double>(ns - lastSwap) / 1e6, inputs,
                        static_cast<double>(ns - traceStart) / 1e6, events);
                    frames++;
                }

                lastSwap = ns;
                inputs = 0;
                events.clear();
                break;
            default: break;
            }
        }

        static_cast<void>(std::fflush(stdout));
    }

    QSize _size{1440, 900};

    bool openFile(const QString& path)
    {
        if(!load(QUrl::fromLocalFile(path), QString::fromLatin1(Application::NativeFileType), u"Generic"_s, {}))
            return false;

        QOpenGLContext::globalShareContext();

        _window = std::make_unique<QQuickWindow>();
        _window->resize(_size);
        _graphDisplay->setParentItem(_window->contentItem());
        _graphDisplay->setSize(_size);

        _swapTimes.reserve(100000);
        QObject::connect(_window.get(), &QQuickWindow::beforeSynchronizing, _window.get(), [this] { trace('s'); },
            Qt::DirectConnection);
        QObject::connect(_window.get(), &QQuickWindow::beforeRendering, _window.get(), [this] { trace('r'); },
            Qt::DirectConnection);
        QObject::connect(_window.get(), &QQuickWindow::afterRendering, _window.get(), [this] { trace('a'); },
            Qt::DirectConnection);
        QObject::connect(_window.get(), &QQuickWindow::frameSwapped, _window.get(), [this]
        {
            trace('w');

            const QMutexLocker locker(&_timesMutex);
            _swapTimes.push_back(_clock.nsecsElapsed());
            _framesSwapped++;
        }, Qt::DirectConnection);

        _window->show();
        if(!QTest::qWaitForWindowExposed(_window.get()))
            return false;

        if(!QTest::qWaitFor([this] { return _graphDisplay->property("initialised").toBool(); }, Timeout))
            return false;

        return waitForCommands();
    }

    // Waits until no frame has been swapped for a while
    bool quiesce(int quietMs = 750)
    {
        QElapsedTimer timer;
        timer.start();
        int frames = _framesSwapped;
        QElapsedTimer quiet;
        quiet.start();

        while(timer.elapsed() < Timeout)
        {
            QTest::qWait(10);
            if(_framesSwapped != frames)
            {
                frames = _framesSwapped;
                quiet.restart();
            }
            else if(quiet.elapsed() >= quietMs)
                return true;
        }

        return false;
    }

    bool waitForFrame()
    {
        const int frames = _framesSwapped;
        return QTest::qWaitFor([&] { return _framesSwapped > frames; }, Timeout);
    }

    static void report(const char* name, std::vector<double> ms)
    {
        if(ms.empty())
        {
            std::println("{:<28} no frames", name);
            return;
        }

        std::ranges::sort(ms);
        const auto at = [&](double q) { return ms.at(static_cast<size_t>(q * static_cast<double>(ms.size() - 1))); };
        double total = 0.0;
        for(const auto m : ms) total += m;

        std::println("{:<28} frames {:4}  mean {:7.2f} ms  median {:7.2f}  p90 {:7.2f}  max {:7.2f}  ({:5.1f} fps)",
            name, ms.size(), total / static_cast<double>(ms.size()), at(0.5), at(0.9), ms.back(),
            1000.0 * static_cast<double>(ms.size()) / total);
        static_cast<void>(std::fflush(stdout));
    }

    // Each step moves the mouse and waits for the frame that shows it
    // An empty frame, or the GPU slowing whilst idle, counts against the next step; timedInputs avoids that
    std::vector<double> dragSteps(QPoint from, QPoint delta, int steps, Qt::MouseButton button)
    {
        std::vector<double> ms;
        QTest::mousePress(_window.get(), button, {}, from);
        waitForFrame();

        for(int step = 1; step <= steps; step++)
        {
            QElapsedTimer timer;
            timer.start();
            trace('i');
            QTest::mouseEvent(QTest::MouseMove, _window.get(), Qt::NoButton, {}, from + (delta * step / steps));
            if(!waitForFrame())
                break;
            ms.push_back(static_cast<double>(timer.nsecsElapsed()) / 1e6);
        }

        QTest::mouseRelease(_window.get(), button, {}, from + delta);
        return ms;
    }

    // Inputs arrive when they're due, whatever the frames are doing, as they do from a user
    struct TimedInput
    {
        int _atMs = 0;
        std::function<void()> _send;

        // Whether it changes what is drawn, and so is waited for
        bool _shown = true;
    };

    // Frame times are from the previous swap, and drawn frame times from the previous drawn frame
    // Latency is from each input to the swap of the first frame that draws it
    struct TimedResult
    {
        std::vector<double> _frameMs;
        std::vector<double> _drawnMs;
        std::vector<double> _latencyMs;
        int _emptyFrames = 0;
    };

    TimedResult timedInputs(const std::vector<TimedInput>& inputs)
    {
        TimedResult result;

        takeTrace();
        const bool wasTracing = _tracing;
        _tracing = true;

        QElapsedTimer timer;
        timer.start();

        for(const auto& input : inputs)
        {
            // The event loop runs, and so frames are drawn, until the next input is due
            while(timer.elapsed() < input._atMs)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 1);

            trace(input._shown ? 'i' : 'n');
            input._send();
        }

        // Long enough for the last input to be shown
        while(timer.elapsed() < inputs.back()._atMs + 250)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 1);

        trace('u');
        const auto traced = takeTrace();

        // A frame that draws the graph spends a while between beforeRendering and afterRendering
        // Qt Quick also draws frames after some synchronises that draw nothing, and spend next to none
        const qint64 DrawingNs = 250'000;

        // Inputs closer together than this are a steady stream, as no input is sent whilst a frame draws
        const qint64 SteadyNs = 100'000'000;

        // Each frame that draws shows every input sent before it began synchronising
        qint64 lastSwap = -1;
        qint64 lastDrawnSwap = -1;
        qint64 syncedAt = -1;
        qint64 renderStart = -1;
        bool drew = false;
        size_t firstUnshown = 0;
        std::vector<qint64> sent;

        // The last input sent at or before a time
        const auto lastSentBy = [&](qint64 ns)
        {
            const auto it = std::ranges::upper_bound(sent, ns);
            return it == sent.begin() ? std::numeric_limits<qint64>::min() / 2 : *std::prev(it);
        };

        for(const auto& [what, ns] : traced)
        {
            if(what == 'u')
                break;

            switch(what)
            {
            case 'i': sent.push_back(ns); break;
            case 's': syncedAt = ns; break;
            case 'r': renderStart = ns; break;
            case 'a': drew = renderStart >= 0 && ns - renderStart > DrawingNs; break;
            case 'w':
                if(lastSwap >= 0 && lastSwap - lastSentBy(lastSwap) < SteadyNs)
                {
                    result._frameMs.push_back(static_cast<double>(ns - lastSwap) / 1e6);

                    if(!drew)
                        result._emptyFrames++;
                }

                if(drew)
                {
                    const bool showsInput = firstUnshown < sent.size() && sent.at(firstUnshown) <= syncedAt;

                    if(showsInput && lastDrawnSwap >= 0 && lastDrawnSwap - lastSentBy(lastDrawnSwap) < SteadyNs)
                        result._drawnMs.push_back(static_cast<double>(ns - lastDrawnSwap) / 1e6);

                    lastDrawnSwap = ns;

                    for(; firstUnshown < sent.size() && sent.at(firstUnshown) <= syncedAt; firstUnshown++)
                        result._latencyMs.push_back(static_cast<double>(ns - sent.at(firstUnshown)) / 1e6);
                }

                lastSwap = ns;
                renderStart = -1;
                drew = false;
                break;
            default: break;
            }
        }

        // With GRAPHIA_BENCHMARK_TRACE set, each of the first frames is shown
        if(qEnvironmentVariableIsSet("GRAPHIA_BENCHMARK_TRACE"))
            printTrace(traced, qEnvironmentVariableIntValue("GRAPHIA_BENCHMARK_TRACE") > 1 ? 100000 : 80);

        _tracing = wasTracing;
        takeTrace();
        return result;
    }

    void report(const char* name, const TimedResult& result)
    {
        report((std::string(name) + ": frames").c_str(), result._frameMs);
        report((std::string(name) + ": drawn").c_str(), result._drawnMs);
        report((std::string(name) + ": latency").c_str(), result._latencyMs);
        std::println("{:<28} {} of {} frames drew nothing", name, result._emptyFrames, result._frameMs.size());
        static_cast<void>(std::fflush(stdout));
    }

    // Moves at a mouse's rate, each at least a pixel from the last
    std::vector<TimedInput> drag(QPoint from, QPoint delta, int durationMs, Qt::MouseButton button, int startMs = 0)
    {
        const int MoveIntervalMs = 8;
        const auto steps = durationMs / MoveIntervalMs;

        std::vector<TimedInput> inputs;
        inputs.reserve(static_cast<size_t>(steps) + 2);
        inputs.push_back({._atMs = startMs,
            ._send = [this, button, from] { QTest::mousePress(_window.get(), button, {}, from); }, ._shown = false});

        for(int step = 1; step <= steps; step++)
        {
            inputs.push_back({._atMs = startMs + (step * MoveIntervalMs), ._send = [this, from, delta, step, steps]
            {
                QTest::mouseEvent(QTest::MouseMove, _window.get(), Qt::NoButton, {}, from + (delta * step / steps));
            }});
        }

        inputs.push_back({._atMs = startMs + durationMs + 100, ._send = [this, button, from, delta]
            { QTest::mouseRelease(_window.get(), button, {}, from + delta); }, ._shown = false});

        return inputs;
    }

    const QPointingDevice* touchpad()
    {
        static const QPointingDevice device(u"benchmark touchpad"_s, 1000, QInputDevice::DeviceType::TouchPad,
            QPointingDevice::PointerType::Finger, QInputDevice::Capability::Position |
            QInputDevice::Capability::Scroll | QInputDevice::Capability::PixelScroll, 2, 0);

        return &device;
    }

    void scroll(QPoint at, QPoint pixelDelta, Qt::ScrollPhase phase)
    {
        QWheelEvent event(at, _window->mapToGlobal(at), pixelDelta, pixelDelta * 2, Qt::NoButton,
            Qt::NoModifier, phase, false, Qt::MouseEventNotSynthesized, touchpad());
        QCoreApplication::sendEvent(_window.get(), &event);
    }

    // Two fingers rotating the graph on a trackpad: scrolls that speed up and slow down,
    // pauses where the fingers rest, then momentum once they lift
    std::vector<TimedInput> trackpadRotate(QPoint at, int durationMs, const std::vector<std::pair<int, int>>& pauses)
    {
        const int ScrollIntervalMs = 8;
        std::vector<TimedInput> inputs;

        inputs.push_back({._atMs = 0, ._send = [this, at] { scroll(at, {}, Qt::ScrollBegin); }, ._shown = false});

        int t = 0;
        for(int elapsed = ScrollIntervalMs; elapsed < durationMs; elapsed += ScrollIntervalMs)
        {
            const auto paused = std::ranges::any_of(pauses, [elapsed](const auto& pause)
                { return elapsed >= pause.first && elapsed < pause.first + pause.second; });

            if(paused)
                continue;

            const auto phase = static_cast<double>(elapsed) / 1000.0 * std::numbers::pi;
            const int dx = 1 + static_cast<int>(6.0 * std::pow(std::sin(phase), 2.0));
            const int dy = (elapsed / ScrollIntervalMs) % 3 == 0 ? 1 : 0;
            t = elapsed;

            inputs.push_back({._atMs = t, ._send = [this, at, dx, dy] { scroll(at, {dx, dy}, Qt::ScrollUpdate); }});
        }

        inputs.push_back({._atMs = t + ScrollIntervalMs,
            ._send = [this, at] { scroll(at, {}, Qt::ScrollEnd); }, ._shown = false});

        // Momentum, slowing to a stop
        for(int i = 0; i < 30; i++)
        {
            const int dx = std::max(1, 6 - (i / 5));
            inputs.push_back({._atMs = t + ((i + 2) * 16),
                ._send = [this, at, dx] { scroll(at, {dx, 0}, Qt::ScrollMomentum); }});
        }

        inputs.push_back({._atMs = t + (33 * 16),
            ._send = [this, at] { scroll(at, {}, Qt::ScrollEnd); }, ._shown = false});

        return inputs;
    }

    // A mouse wheel turned a notch at a time
    std::vector<TimedInput> wheelNotches(QPoint at, int angle, int count, int intervalMs)
    {
        std::vector<TimedInput> inputs;
        inputs.reserve(static_cast<size_t>(count));

        for(int i = 0; i < count; i++)
        {
            inputs.push_back({._atMs = i * intervalMs, ._send = [this, at, angle]
            {
                QWheelEvent event(at, _window->mapToGlobal(at), {}, {0, angle},
                    Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
                QCoreApplication::sendEvent(_window.get(), &event);
            }});
        }

        return inputs;
    }

    std::vector<double> wheelSteps(QPoint position, int angle, int steps)
    {
        std::vector<double> ms;
        for(int step = 0; step < steps; step++)
        {
            QElapsedTimer timer;
            timer.start();
            QWheelEvent event(position, _window->mapToGlobal(position), {}, {0, angle},
                Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(_window.get(), &event);
            if(!waitForFrame())
                break;
            ms.push_back(static_cast<double>(timer.nsecsElapsed()) / 1e6);
        }

        return ms;
    }

    // The frames swapped from now until the picture is still
    std::pair<double, int> timeUntilStill()
    {
        const auto numSwaps = [this]
        {
            const QMutexLocker locker(&_timesMutex);
            return _swapTimes.size();
        };

        const auto first = numSwaps();
        const auto start = _clock.nsecsElapsed();

        // Longer than any frame that accumulates samples takes
        quiesce(3000);

        const QMutexLocker locker(&_timesMutex);
        if(_swapTimes.size() == first)
            return {0.0, 0};

        return {static_cast<double>(_swapTimes.back() - start) / 1e6, static_cast<int>(_swapTimes.size() - first)};
    }

public:
    static void initMain()
    {
        RenderTest::initMain();

        // No debug context; it slows the driver
        qunsetenv("QSG_OPENGL_DEBUG");
        qunsetenv("OPENGL_DEBUG");

        // Without vsync, frame times are what the frames cost
        // GRAPHIA_BENCHMARK_VSYNC presents them as Graphia does
        if(!qEnvironmentVariableIsSet("GRAPHIA_BENCHMARK_VSYNC"))
        {
            auto format = QSurfaceFormat::defaultFormat();
            format.setSwapInterval(0);
            QSurfaceFormat::setDefaultFormat(format);
        }
    }

private slots:
    void initTestCase()
    {
        TestEnvironment::initialise();
        QVERIFY(createApplication());
        _clock.start();
    }

    void cleanupTestCase()
    {
        close();
        destroyApplication();
    }

    void interact()
    {
        const auto path = qEnvironmentVariable("GRAPHIA_BENCHMARK_FILE");
        if(path.isEmpty())
            QSKIP("GRAPHIA_BENCHMARK_FILE is not set");

        if(const auto w = qEnvironmentVariableIntValue("GRAPHIA_BENCHMARK_WIDTH"); w > 0)
            _size = {w, qEnvironmentVariableIntValue("GRAPHIA_BENCHMARK_HEIGHT")};

        // Without accumulation, what is still is drawn at the detail interaction has
        if(qEnvironmentVariableIsSet("GRAPHIA_BENCHMARK_ACCUMULATE"))
            u::setPref(u"visuals/improveStaticImages"_s,
                qEnvironmentVariableIntValue("GRAPHIA_BENCHMARK_ACCUMULATE") != 0);

        QElapsedTimer timer;
        timer.start();
        QVERIFY(openFile(path));
        QVERIFY(!graph().nodeIds().empty());
        std::println("Loaded and initialised in {} ms; window {}x{} at dpr {:.1f}",
            timer.elapsed(), _size.width(), _size.height(), _window->devicePixelRatio());

        auto [settleMs, settleFrames] = timeUntilStill();
        std::println("{:<28} {} frames over {:.0f} ms", "initial settle", settleFrames, settleMs);

        const auto repeats = std::max(1, qEnvironmentVariableIntValue("GRAPHIA_BENCHMARK_REPEATS"));
        const QPoint centre(_size.width() / 2, _size.height() / 2);

        // With GRAPHIA_BENCHMARK_IMAGES naming a directory, what is drawn once still is saved there
        const auto imagesDir = qEnvironmentVariable("GRAPHIA_BENCHMARK_IMAGES");
        int imageIndex = 0;

        auto saveImage = [&](const char* name)
        {
            if(!imagesDir.isEmpty())
            {
                const auto baseName = u"%1 %2.png"_s.arg(imageIndex++).arg(QString::fromLatin1(name));
                const auto image = _window->grabWindow().convertToFormat(QImage::Format_RGB32);
                image.save(u"%1/%2"_s.arg(imagesDir, baseName));

                // And with GRAPHIA_BENCHMARK_REFERENCE naming another, how it differs from what was saved there
                const auto referenceDir = qEnvironmentVariable("GRAPHIA_BENCHMARK_REFERENCE");
                const QImage reference(u"%1/%2"_s.arg(referenceDir, baseName));

                if(!referenceDir.isEmpty() && reference.size() == image.size())
                {
                    const auto converted = reference.convertToFormat(QImage::Format_RGB32);
                    int differing = 0;
                    int differingAtAll = 0;
                    int largest = 0;

                    for(int y = 0; y < image.height(); y++)
                    {
                        const auto* a = reinterpret_cast<const QRgb*>(image.constScanLine(y));
                        const auto* b = reinterpret_cast<const QRgb*>(converted.constScanLine(y));

                        for(int x = 0; x < image.width(); x++)
                        {
                            const int difference = std::max({std::abs(qRed(a[x]) - qRed(b[x])),
                                std::abs(qGreen(a[x]) - qGreen(b[x])), std::abs(qBlue(a[x]) - qBlue(b[x]))});

                            largest = std::max(largest, difference);
                            differingAtAll += difference > 0 ? 1 : 0;
                            if(difference > 8)
                                differing++;
                        }
                    }

                    std::println("    vs reference: of {} pixels, {} differ, {} by more than 8, largest difference {}",
                        static_cast<long long>(image.width()) * image.height(), differingAtAll, differing, largest);
                }
            }
        };

        const auto still = [&](const char* name)
        {
            auto [ms, frames] = timeUntilStill();
            std::println("{:<28} {} frames over {:.0f} ms", name, frames, ms);

            saveImage(name);
        };

        // Selecting changes the visuals, which are rebuilt and drawn
        const auto selectionLatency = [&](const char* name, const auto& fn)
        {
            const int framesBefore = _framesSwapped;
            QElapsedTimer selectionTimer;
            selectionTimer.start();
            qint64 visualsMs = -1;

            const auto connection = QObject::connect(graphModel(), &GraphModel::visualsChanged,
                _document.get(), [&] { visualsMs = selectionTimer.elapsed(); });

            fn();
            QVERIFY(QTest::qWaitFor([&] { return visualsMs >= 0; }, Timeout));
            QObject::disconnect(connection);

            // The first frame swapped once the visuals have changed shows them
            const int framesAtVisuals = _framesSwapped;
            QVERIFY(QTest::qWaitFor([&] { return _framesSwapped > framesAtVisuals; }, Timeout));
            std::println("{:<28} visuals after {} ms, shown after {} ms ({} frames between)", name,
                visualsMs, selectionTimer.elapsed(), framesAtVisuals - framesBefore);
            static_cast<void>(std::fflush(stdout));
            quiesce();
            saveImage(name);
        };

        // With GRAPHIA_BENCHMARK_TIMED_ONLY set, only inputs that arrive as a user's do are timed
        const bool timedOnly = qEnvironmentVariableIsSet("GRAPHIA_BENCHMARK_TIMED_ONLY");

        for(int i = 0; i < 3 && !timedOnly; i++)
        {
            selectionLatency("select a node", [&]
            {
                const auto& nodeIds = graph().nodeIds();
                _document->selectionManager()->selectNode(nodeIds.at((static_cast<size_t>(i) * 1000) % nodeIds.size()));
            });
            selectionLatency("clear selection", [&] { _document->selectionManager()->clearNodeSelection(); });
        }

        if(!timedOnly) selectionLatency("select many nodes", [&]
        {
            NodeIdSet nodeIds;
            for(size_t i = 0; i < graph().nodeIds().size(); i += 50)
                nodeIds.insert(graph().nodeIds().at(i));

            _document->selectionManager()->selectNodes(nodeIds);
        });
        if(!timedOnly) selectionLatency("clear selection", [&] { _document->selectionManager()->clearNodeSelection(); });

        for(int repeat = 0; repeat < repeats; repeat++)
        {
            // Zooming out doesn't undo zooming in exactly, so each repeat starts from the same view
            if(repeat > 0)
            {
                _graphDisplay->resetView();
                still("reset view");
            }

            // Inputs arrive as a user's do, whatever the frames are doing
            report("drag at 120Hz", timedInputs(drag(centre - QPoint(300, 0), {600, 120}, 4000, Qt::LeftButton)));
            still("accumulate after drag");

            {
                // Each press soon follows the last release, about when accumulation would begin
                std::vector<TimedInput> drags;
                for(int i = 0; i < 6; i++)
                {
                    const QPoint delta(i % 2 == 0 ? 300 : -300, 0);
                    auto inputs = drag(centre - QPoint(150, 0), delta, 300, Qt::LeftButton, i * 700);
                    drags.insert(drags.end(), inputs.begin(), inputs.end());
                }

                report("short drags", timedInputs(drags));
                still("accumulate after short drags");
            }

            {
                // Each press is a while after the last release, landing somewhere in the picture's refinement
                // The pause is timed from the release, since sending input waits on frames
                const std::array<int, 4> pausesMs{350, 500, 800, 1200};
                const QPoint from = centre - QPoint(150, 0);

                std::vector<double> latencyMs;
                std::vector<double> pressMs;
                pressMs.reserve(pausesMs.size());

                for(size_t i = 0; i <= pausesMs.size(); i++)
                {
                    const QPoint delta(i % 2 == 0 ? 300 : -300, 0);

                    auto inputs = drag(from, delta, 300, Qt::LeftButton);
                    inputs.pop_back(); // Released below, so that the pause is timed from it
                    inputs.front()._shown = true; // The press waits on whatever is being drawn

                    const auto result = timedInputs(inputs);
                    QTest::mouseRelease(_window.get(), Qt::LeftButton, {}, from + delta);

                    if(i > 0 && !result._latencyMs.empty())
                    {
                        pressMs.push_back(result._latencyMs.front());
                        latencyMs.insert(latencyMs.end(), result._latencyMs.begin(), result._latencyMs.end());
                    }

                    if(i < pausesMs.size())
                    {
                        QElapsedTimer pause;
                        pause.start();
                        while(pause.elapsed() < pausesMs.at(i))
                            QCoreApplication::processEvents(QEventLoop::AllEvents, 1);
                    }
                }

                report("drags during refinement", latencyMs);
                std::print("{:<28}", "  press to first frame");
                for(auto ms : pressMs)
                    std::print(" {:7.1f}", ms);
                std::println(" ms, after pauses of 350 500 800 1200 ms");
                static_cast<void>(std::fflush(stdout));

                still("accumulate after drags during refinement");
            }

            report("trackpad rotate", timedInputs(trackpadRotate(centre, 3000, {{800, 150}, {1700, 90}, {2300, 60}})));
            still("accumulate after trackpad");

            report("wheel every 120ms", timedInputs(wheelNotches(centre, 120, 12, 120)));
            still("accumulate after wheel");

            report("wheel every 50ms", timedInputs(wheelNotches(centre, -120, 12, 50)));
            still("accumulate after wheel");

            if(timedOnly)
                continue;

            // With GRAPHIA_BENCHMARK_TRACE set, each of the first frames of the rotate is shown
            _tracing = qEnvironmentVariableIsSet("GRAPHIA_BENCHMARK_TRACE");
            report("rotate (overview)", dragSteps(centre - QPoint(200, 0), {400, 120}, 120, Qt::LeftButton));
            if(_tracing)
                printTrace(takeTrace(), 40);

            _tracing = false;
            still("accumulate after rotate");

            report("zoom in", wheelSteps(centre, 120, 30));
            still("accumulate after zoom");

            report("rotate (zoomed)", dragSteps(centre - QPoint(200, 0), {400, 120}, 120, Qt::LeftButton));
            still("accumulate after rotate");

            report("zoom out", wheelSteps(centre, -120, 30));
            still("accumulate after zoom out");
        }
    }
};
} // namespace

QTEST_MAIN(TestRenderPerformance)
#include "tst_renderperformance.moc"
