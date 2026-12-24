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

#ifndef FRAMEACCUMULATOR_H
#define FRAMEACCUMULATOR_H

#include "openglfunctions.h"
#include "screenpass.h"
#include "screentexture.h"

#include <QElapsedTimer>
#include <QOpenGLShaderProgram>
#include <QVector2D>

// Averages frames drawn at points within each pixel, as a supersampled image would
class FrameAccumulator : public OpenGLFunctions
{
public:
    FrameAccumulator();

    FrameAccumulator(const FrameAccumulator&) = delete;
    FrameAccumulator& operator=(const FrameAccumulator&) = delete;

    bool resize(int width, int height);
    void setEnabled(bool enabled);

    void setShowInterimFrames(bool showInterimFrames);
    void setHandoverMilliseconds(int handoverMilliseconds) { _handoverMilliseconds = handoverMilliseconds; }

    void restart();

    // Unchanged pixels stay on screen while the image accumulates again
    void restartWhereNecessary();

    int msSinceRestart() const;
    bool complete() const;
    bool accumulating() const { return _enabled && !complete(); }
    bool handingOver() const { return complete() && _showInterimFrames && _accumulatedAlpha < 1.0f; }

    bool nextFrameIsSample() const { return accumulating() && (_interimFrameDrawn || !_showInterimFrames); }
    QVector2D nextSampleOffset() const;

    void add(GLuint image);

    GLuint beginInterimFrame();
    void drawInterimFrame(GLuint framebuffer);
    void draw(GLuint framebuffer);

private:
    bool _enabled = false;
    bool _showInterimFrames = false;
    int _numSamples = 0;
    int _width = 0;
    int _height = 0;

    ScreenTexture _mean{GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, GL_LINEAR};

    ScreenTexture _interimFrame{GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST};
    bool _interimFrameDrawn = false;

    ScreenTexture _lastInterimFrame{GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST};
    bool _keepUnchangedPixels = false;

    // What the mean fades in over
    ScreenTexture _publishedFrame{GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST};

    QElapsedTimer _restarted;
    QElapsedTimer _handover;
    int _handoverMilliseconds = 500;
    float _accumulatedAlpha = 0.0f;

    QOpenGLShaderProgram _copyShader;
    QOpenGLShaderProgram _copyChangesShader;
    ScreenPass _screenPass;

    void drawMean(GLuint framebuffer, float alpha);
    void blend(GLuint image, float alpha);
};

#endif // FRAMEACCUMULATOR_H
