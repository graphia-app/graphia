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
import QtQuick.Window
import QtTest

import Graphia.Controls

TestCase
{
    name: "DoubleSpinBox"
    when: windowShown

    Component { id: spinBoxComponent; DoubleSpinBox { editable: true } }

    // A TestCase is invisible, and so would be a spin box parented to it
    Window
    {
        id: window
        width: 300
        height: 100
        visible: true
    }

    function test_validation_data()
    {
        return [
            {tag: "whole number", decimals: 0, text: "3", expected: true},
            {tag: "whole number beyond 32 bits", decimals: 0, text: "3000000000", expected: true},
            {tag: "decimal in place of a whole number", decimals: 0, text: "1" + Qt.locale().decimalPoint + "5", expected: false},
            {tag: "decimal", decimals: 2, text: "1" + Qt.locale().decimalPoint + "25", expected: true},
            {tag: "too many decimals", decimals: 2, text: "1" + Qt.locale().decimalPoint + "255", expected: false},
            {tag: "text", decimals: 2, text: "abc", expected: false}
        ];
    }

    function test_validation(data)
    {
        let doubleSpinBox = createTemporaryObject(spinBoxComponent, window.contentItem,
            {from: 0, to: 5000000000, decimals: data.decimals, width: 200});
        let textInput = doubleSpinBox.contentItem.contentItem;

        textInput.text = data.text;
        compare(textInput.acceptableInput, data.expected);
    }
}
