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
import QtTest

import Graphia.Controls

TestCase
{
    name: "DraggableList"
    when: windowShown
    width: 200
    height: 200
    visible: true

    Component
    {
        id: listComponent

        DraggableList
        {
            model: ["a", "b", "c"]
            alignment: Qt.AlignLeft
            component: Component
            {
                Text
                {
                    property int index: -1
                    property string value: ""

                    width: 100
                    height: 30
                    text: value
                }
            }
        }
    }

    SignalSpy { id: itemMovedSpy; signalName: "itemMoved" }

    property DraggableList list: null

    function init()
    {
        list = listComponent.createObject(this);
        itemMovedSpy.target = list;
        itemMovedSpy.clear();
        tryVerify(() => list.height > 0);
    }

    function cleanup()
    {
        list.destroy();
        list = null;
    }

    function values() { return [0, 1, 2].map(index => (list.itemAt(index) as Text).text); }

    // Drags the first item to where the second is
    function dragFirstItem()
    {
        let rowHeight = list.height / 3;

        mousePress(list, 50, rowHeight * 0.5);
        for(let i = 1; i <= 10; i++)
            mouseMove(list, 50, rowHeight * (0.5 + (i * 0.1)));
    }

    function test_move()
    {
        dragFirstItem();
        compare(values(), ["b", "a", "c"]);

        mouseRelease(list, 50, list.height * 0.5);
        compare(itemMovedSpy.count, 1);
        compare(itemMovedSpy.signalArguments[0][0], 0);
        compare(itemMovedSpy.signalArguments[0][1], 1);
        compare(values(), ["b", "a", "c"]);
    }

    function test_cantMove()
    {
        dragFirstItem();
        list.canMove = false;
        mouseRelease(list, 50, list.height * 0.5);

        compare(itemMovedSpy.count, 0);
        compare(values(), ["a", "b", "c"]);
    }

    // As when it's disabled during a drag
    function test_canceled()
    {
        dragFirstItem();
        list.canMove = false;
        list.enabled = false;
        mouseRelease(list, 50, list.height * 0.5);
        list.enabled = true;

        compare(itemMovedSpy.count, 0);
        compare(values(), ["a", "b", "c"]);

        // The item is back in its place
        let item = list.itemAt(0);
        tryVerify(() => item.mapToItem(list, 0, 0).y < item.height);
    }
}
