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

#include "texelarrayframebuffer.h"

#include "texelarray.h"

#include <array>

TexelArrayFramebuffer::TexelArrayFramebuffer()
{
    resolveOpenGLFunctions();
    glGenFramebuffers(1, &_framebuffer);
}

TexelArrayFramebuffer::~TexelArrayFramebuffer()
{
    glDeleteFramebuffers(1, &_framebuffer);
}

void TexelArrayFramebuffer::attach(std::span<TexelArray* const> targets)
{
    glBindFramebuffer(GL_FRAMEBUFFER, _framebuffer);

    GLenum attachment = GL_COLOR_ATTACHMENT0;

    for(const auto* target : targets)
        glFramebufferTexture2D(GL_FRAMEBUFFER, attachment++, GL_TEXTURE_2D, target->texture(), 0);

    for(size_t i = targets.size(); i < _numAttached; i++)
    {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(i),
            GL_TEXTURE_2D, 0, 0);
    }

    _numAttached = targets.size();
}

void TexelArrayFramebuffer::drawInto(std::span<TexelArray* const> targets)
{
    attach(targets);

    std::array<GLenum, 4> drawBuffers = {};

    for(size_t i = 0; i < targets.size(); i++)
        drawBuffers.at(i) = GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(i);

    glDrawBuffers(static_cast<GLsizei>(targets.size()), drawBuffers.data());
    glViewport(0, 0, targets.front()->width(), targets.front()->height());
}

void TexelArrayFramebuffer::drawInto(std::initializer_list<TexelArray*> targets)
{
    drawInto(std::span(targets.begin(), targets.size()));
}

void TexelArrayFramebuffer::copyRows(const TexelArray& destination, int firstRow, int numRows)
{
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glBindTexture(GL_TEXTURE_2D, destination.texture());
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, firstRow, 0, firstRow, destination.width(), numRows);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void TexelArrayFramebuffer::readFrom(TexelArray& source)
{
    std::array<TexelArray*, 1> targets = {&source};
    attach(targets);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
}
