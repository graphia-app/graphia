include(${CMAKE_SOURCE_DIR}/source/common.cmake)

find_package(Qt6 REQUIRED COMPONENTS Concurrent QmlModels Quick Widgets Xml)

if(EMSCRIPTEN)
    set(WASM_SOURCES wasmlocalfileaccess.h wasmlocalfileaccess.cpp)
endif()

qt_add_qml_module(utils_qml
    URI Graphia.Utils
    STATIC
    QML_FILES
        Constants.js
        CanvasPaletteHelper.qml
        MenuUtils.js
        Utils.js
    SOURCES
        int64validator.h int64validator.cpp
        modelcompleter.h modelcompleter.cpp
        nativeutils.h nativeutils.cpp
        nodeattributetabledisplaymodel.h nodeattributetabledisplaymodel.cpp
        preferences.h preferences.cpp
        sortfilterproxymodel.h sortfilterproxymodel.cpp
        ${WASM_SOURCES}
)

create_automoc_include_dir(utils_qml)

target_link_libraries(utils_qml PRIVATE shared)

target_link_libraries(utils_qml
    PRIVATE Qt6::Concurrent Qt6::QmlModels Qt6::Quick Qt6::Widgets Qt6::Xml
)
