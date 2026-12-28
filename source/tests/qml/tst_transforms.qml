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

import Graphia

TestCase
{
    name: "Transforms"
    when: windowShown
    width: 600
    height: 200
    visible: true

    readonly property Document document: testHelper.clusteredDocument
    property list<string> initialTransforms: []

    Component { id: transformsComponent; Transforms { document: testHelper.clusteredDocument } }
    property Transforms transforms: null

    function init()
    {
        initialTransforms = document.transforms;
        transforms = createTemporaryObject(transformsComponent, this);
    }

    function waitForTransforms(expected)
    {
        tryVerify(() => !document.busy && document.transforms.join() === expected.join());
    }

    function textInputs(item)
    {
        let found = item instanceof TextInput && item.visible ? [item] : [];
        return item.children.reduce((all, child) => all.concat(textInputs(child)), found);
    }

    // Type into the last transform's value, but don't press return
    function typeValue(text)
    {
        waitForRendering(transforms);

        let textInput = textInputs(transforms).pop();
        mouseDoubleClickSequence(textInput);
        tryCompare(textInput, "activeFocus", true);

        textInput.selectAll();
        for(let key of text)
            keyClick(key);
    }

    // The edit finishes when the control is disabled
    function test_disabledDuringEdit()
    {
        typeValue("0.7");
        transforms.enabled = false;
        waitForTransforms(["LouvainCluster with Granularity = 0.7"]);

        document.undo();
        waitForTransforms(initialTransforms);
    }

    // The edit finishes when the control is destroyed, along with its transform
    function test_undoneDuringEdit()
    {
        let transform = "RemoveNodes where $NodeDegree > 100";
        document.update([transform]);
        waitForTransforms([...initialTransforms, transform]);

        typeValue("70");
        document.undo();
        waitForTransforms(initialTransforms);
        waitForRendering(transforms);
        compare(document.transforms, initialTransforms);
    }
}
