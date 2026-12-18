set(qrosscore_SRCS
    qrossconfig.cpp
    interpreter.cpp
    context.cpp
    script.cpp
    manager.cpp
    metafunction.cpp
    number.cpp
    object.cpp
    published.cpp
    sequence.cpp
)

set(qrosscore_HEADERS
    qross_export.h
    qrossconfig.h
    error.h
    wrapperinterface.h
    metatype.h
    metafunction.h
    number.h
    sequence.h
    interpreter.h
    context.h
    script.h
    manager.h
    object.h
    published.h
    config.h
    settings.h
)

add_library(qrosscore${SHLIB_SUFFIX} SHARED ${qrosscore_SRCS} ${qrosscore_HEADERS})
add_library(Qross::Core ALIAS qrosscore${SHLIB_SUFFIX})

# Headers are included as <qross/core/...>, so the include root is the
# directory containing this project.
target_include_directories(qrosscore${SHLIB_SUFFIX}
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/..>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_link_libraries(qrosscore${SHLIB_SUFFIX} PUBLIC Qt6::Core)
# The headers use std::expected.
target_compile_features(qrosscore${SHLIB_SUFFIX} PUBLIC cxx_std_23)
target_compile_definitions(qrosscore${SHLIB_SUFFIX} PRIVATE QROSS_INSTALL_LIBDIR="${CMAKE_INSTALL_FULL_LIBDIR}")
set_target_properties(qrosscore${SHLIB_SUFFIX} PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
    DEFINE_SYMBOL qrosscore_EXPORTS
)

install(TARGETS qrosscore${SHLIB_SUFFIX} LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES ${qrosscore_HEADERS} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/qross/core COMPONENT Devel)

configure_file(qrosscore.pc.in ${CMAKE_CURRENT_BINARY_DIR}/qrosscore.pc @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/qrosscore.pc DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
