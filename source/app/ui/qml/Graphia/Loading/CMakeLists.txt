include(${CMAKE_SOURCE_DIR}/source/common.cmake)

find_package(Qt6 REQUIRED COMPONENTS Quick Concurrent)

qt_add_qml_module(loading_qml
    URI Graphia.Loading
    STATIC
    DEPENDENCIES Graphia.SharedTypes
    SOURCES
        adjacencymatrixtabulardataparser.h adjacencymatrixtabulardataparser.cpp
        tabulardataparser.h tabulardataparser.cpp
)

create_automoc_include_dir(loading_qml)

target_link_libraries(loading_qml
    PRIVATE Qt6::Quick Qt6::Concurrent shared
)
