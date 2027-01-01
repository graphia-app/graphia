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

import QtQuick
import QtQuick.Controls
import QtTest

import Graphia
import Graphia.Controls

TestCase
{
    id: root
    name: "TransformOrder"
    when: windowShown

    // A TestCase is invisible, and so would be a list parented to it, receiving no input
    ApplicationWindow
    {
        id: window
        width: 600
        height: 400
        visible: true
    }

    readonly property Document document: testHelper.clusteredDocument
    property bool cancelCommands: false

    // Cancels a command before it has done anything
    Connections
    {
        target: root.document
        enabled: root.cancelCommands

        function onCommandIsCancellableChanged()
        {
            if(root.document.commandIsCancellable)
                root.document.cancelCommand();
        }
    }

    Component { id: transformsComponent; Transforms { document: root.document; mainWindow: window } }

    property var transforms: null
    property var list: null

    function findList(item)
    {
        if(item instanceof DraggableList)
            return item;

        for(let child of item.children)
        {
            let found = findList(child);
            if(found !== null)
                return found;
        }

        return null;
    }

    function init()
    {
        document.update(["PageRank"]);
        tryVerify(() => document.transforms.length === 2 && !document.busy);

        transforms = transformsComponent.createObject(window.contentItem);
        list = findList(transforms);
        verify(list !== null);
        tryVerify(() => list.count === 2 && list.height > 0);
    }

    function cleanup()
    {
        cancelCommands = false;
        list = null;
        transforms.destroy();
        transforms = null;
        wait(0);

        document.undo();
        tryVerify(() => document.transforms.length === 1 && !document.busy);
    }

    function shownTransforms()
    {
        let values = [];
        for(let index = 0; index < list.count; index++)
            values.push(list.itemAt(index).value);

        return values;
    }

    function dragFirstTransformToSecond()
    {
        // In the margin, clear of any controls
        const x = 2;
        let rowHeight = list.height / list.count;
        let from = rowHeight * 0.5;
        let to = rowHeight * 1.5;

        mousePress(list, x, from);
        for(let y = from; y <= to; y += 2)
            mouseMove(list, x, y);

        mouseRelease(list, x, to);
        tryVerify(() => !document.busy);
    }

    function test_moveThenUndo()
    {
        let [first, second] = document.transforms;

        dragFirstTransformToSecond();
        compare(document.transforms.slice(), [second, first]);
        compare(shownTransforms(), [second, first]);

        document.undo();
        tryVerify(() => !document.busy);
        compare(document.transforms.slice(), [first, second]);
        compare(shownTransforms(), [first, second]);
    }

    function test_cancelledMoveIsPutBack()
    {
        let [first, second] = document.transforms;

        cancelCommands = true;
        dragFirstTransformToSecond();
        compare(document.transforms.slice(), [first, second]);
        compare(shownTransforms(), [first, second]);
    }
}
