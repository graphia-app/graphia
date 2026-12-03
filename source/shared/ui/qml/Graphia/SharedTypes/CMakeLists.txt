include(${CMAKE_SOURCE_DIR}/source/common.cmake)

find_package(Qt6 REQUIRED COMPONENTS Quick)

qt_add_qml_module(sharedtypes_qml
    URI Graphia.SharedTypes
    STATIC
    SOURCES
        attributeflag.h
        elementtype.h elementtype.cpp
        foreigntypes.h
        graphsizeestimateplot.h graphsizeestimateplot.cpp
        pairwisecolumntype.h
        valuetype.h
)

create_automoc_include_dir(sharedtypes_qml)

target_link_libraries(sharedtypes_qml
    PRIVATE Qt6::Quick thirdparty shared
)
