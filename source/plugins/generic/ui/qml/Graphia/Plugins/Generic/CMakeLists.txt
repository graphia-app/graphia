include(${CMAKE_SOURCE_DIR}/source/common.cmake)

find_package(Qt6 REQUIRED COMPONENTS Quick)

qt_add_qml_module(generic_qml
    URI Graphia.Plugins.Generic
    STATIC
    QML_FILES
        Main.qml
        MatrixParameters.qml
        PairwiseParameters.qml
    RESOURCES
        matrix.svg
        table.svg
        tools.svg
)

create_automoc_include_dir(generic_qml)

target_link_libraries(generic_qml
    PRIVATE Qt6::Quick
)
