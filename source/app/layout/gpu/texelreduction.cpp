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

#include "texelreduction.h"

#include "texelarrayframebuffer.h"

#include <QOpenGLShaderProgram>
#include <QString>

#include <algorithm>
#include <vector>

using namespace Qt::Literals::StringLiterals;

const size_t TexelReduction::ChunkSize = 256;

TexelReduction::TexelReduction(size_t inputSize, size_t numOutputs, GLenum internalFormat) :
    _numOutputs(numOutputs), _internalFormat(internalFormat)
{
    resolveOpenGLFunctions();
    resize(inputSize);
}

void TexelReduction::resize(size_t inputSize)
{
    const int MaximumStageWidth = 1024;

    _inputSize = inputSize;
    _numStages = 0;
    _stages.clear();

    auto size = inputSize;

    do
    {
        size = std::max<size_t>((size + ChunkSize - 1) / ChunkSize, 1);
        const auto width = std::min(MaximumStageWidth, static_cast<int>(size));

        for(size_t output = 0; output < _numOutputs; output++)
            _stages.emplace_back(size, width, _internalFormat);

        _numStages++;
    }
    while(size > 1);
}

TexelArray& TexelReduction::stage(size_t index, size_t output)
{
    return _stages.at((index * _numOutputs) + output);
}

TexelArray& TexelReduction::result(size_t output)
{
    return stage(_numStages - 1, output);
}

void TexelReduction::run(TexelArrayFramebuffer& framebuffer,
    QOpenGLShaderProgram& first, QOpenGLShaderProgram& reduce)
{
    std::vector<TexelArray*> outputs(_numOutputs);
    auto inputSize = _inputSize;

    for(size_t index = 0; index < _numStages; index++)
    {
        auto& program = index == 0 ? first : reduce;
        program.bind();

        for(size_t output = 0; output < _numOutputs; output++)
        {
            outputs.at(output) = &stage(index, output);

            if(index > 0)
            {
                stage(index - 1, output).bind(program,
                    qPrintable(u"previousStage[%1]"_s.arg(output)), static_cast<int>(output));
            }
        }

        framebuffer.drawInto(outputs);
        program.setUniformValue("outputWidth", outputs.front()->width());
        program.setUniformValue("inputSize", static_cast<GLint>(inputSize));
        glDrawArrays(GL_TRIANGLES, 0, 3);

        inputSize = outputs.front()->size();
    }
}
