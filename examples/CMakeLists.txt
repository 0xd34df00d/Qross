# Programs that show Qross at work, each with the scripts it runs. The tests
# run every program with each of its scripts and compare what it prints with
# the expected.txt next to it, so that the examples stay true.

# Adds the test NAME, which runs the example EXAMPLE with ARGUMENT, a file or
# directory of the example.
function(qross_add_example_test name example argument)
    if(NOT BUILD_TESTING)
        return()
    endif()
    set(directory ${CMAKE_CURRENT_SOURCE_DIR}/${example})
    add_test(NAME ${name}
        COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:example_${example}> -DSCRIPT=${directory}/${argument}
            -DEXPECTED=${directory}/expected.txt -P ${CMAKE_CURRENT_SOURCE_DIR}/RunExample.cmake)
    qross_set_test_environment(${name})
    set_tests_properties(${name} PROPERTIES SKIP_RETURN_CODE 77)
endfunction()

# Adds the example in the directory NAME, built from its main.cpp and linked
# with LIBRARIES. Each of its SCRIPTS becomes a test named after the language
# of the script, unless that language is not built.
function(qross_add_example name)
    cmake_parse_arguments(PARSE_ARGV 1 example "" "" "LIBRARIES;SCRIPTS")
    add_executable(example_${name} ${name}/main.cpp)
    target_link_libraries(example_${name} PRIVATE Qross::Core ${example_LIBRARIES})
    foreach(script IN LISTS example_SCRIPTS)
        cmake_path(GET script EXTENSION LAST_ONLY extension)
        if(extension IN_LIST QROSS_EXAMPLE_EXTENSIONS)
            qross_add_example_test(example_${name}_${QROSS_EXAMPLE_LANGUAGE${extension}} ${name} ${script})
        endif()
    endforeach()
endfunction()

set(QROSS_EXAMPLE_EXTENSIONS)
if(QROSS_WITH_JAVASCRIPT)
    list(APPEND QROSS_EXAMPLE_EXTENSIONS .js)
    set(QROSS_EXAMPLE_LANGUAGE.js javascript)
endif()
if(QROSS_WITH_PYTHON)
    list(APPEND QROSS_EXAMPLE_EXTENSIONS .py)
    set(QROSS_EXAMPLE_LANGUAGE.py python)
endif()
if(QROSS_WITH_RUBY)
    list(APPEND QROSS_EXAMPLE_EXTENSIONS .rb)
    set(QROSS_EXAMPLE_LANGUAGE.rb ruby)
endif()

qross_add_example(hello SCRIPTS hello.js hello.py hello.rb)
qross_add_example(signals SCRIPTS signals.js signals.py signals.rb)
qross_add_example(models SCRIPTS models.js models.py models.rb)
qross_add_example(callbacks SCRIPTS callbacks.js callbacks.py callbacks.rb)
qross_add_example(qml SCRIPTS qml.js)
if(QROSS_JAVASCRIPT_WIDGETS)
    qross_add_example(widgets LIBRARIES Qt6::Widgets SCRIPTS widgets.js)
endif()
if(QROSS_WITH_PYTHON)
    # Skipped where neither PySide6 nor PyQt6 is installed.
    qross_add_example(bindings LIBRARIES Qt6::Widgets SCRIPTS bindings.py)
endif()
if(QROSS_WITH_JAVASCRIPT AND QROSS_WITH_PYTHON AND QROSS_WITH_RUBY)
    # Its directory of plugins has one in each language.
    qross_add_example(plugins)
    qross_add_example_test(example_plugins plugins plugins)
endif()
