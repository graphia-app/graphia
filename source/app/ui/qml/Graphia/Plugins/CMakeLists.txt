include(${CMAKE_SOURCE_DIR}/source/common.cmake)

find_package(Qt6 REQUIRED COMPONENTS Quick)

qt_add_qml_module(plugins_qml
    URI Graphia.Plugins
    STATIC
    QML_FILES
        PluginContent.qml
        BaseParameterDialog.qml
        Templates.qml
)

create_automoc_include_dir(plugins_qml)

target_link_libraries(plugins_qml
    PRIVATE Qt6::Quick
)
