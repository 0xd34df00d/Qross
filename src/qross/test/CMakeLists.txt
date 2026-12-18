add_executable(qrosstest testobject.cpp testobject.h main.cpp)
target_link_libraries(qrosstest PRIVATE Qross::Core Qt6::Widgets)

# Leaves its Manager to static destruction; the console runner destroys its
# own in main().
add_executable(qrossstatic staticmanager.cpp)
target_link_libraries(qrossstatic PRIVATE Qross::Core)

add_executable(tst_manager tst_manager.cpp)
target_link_libraries(tst_manager PRIVATE Qross::Core Qt6::Test)
add_test(NAME manager COMMAND tst_manager)
qross_set_test_environment(manager)

add_executable(tst_metafunction tst_metafunction.cpp)
target_link_libraries(tst_metafunction PRIVATE Qross::Core Qt6::Test)
add_test(NAME metafunction COMMAND tst_metafunction)

add_executable(tst_number tst_number.cpp)
target_link_libraries(tst_number PRIVATE Qross::Core Qt6::Test)
add_test(NAME number COMMAND tst_number)

add_executable(tst_script tst_script.cpp)
target_link_libraries(tst_script PRIVATE Qross::Core Qt6::Test)
add_test(NAME script COMMAND tst_script)

# The runner must fail for a file that no interpreter claims.
qross_add_script_test(qrosstest_rejects_unknown_files ${CMAKE_CURRENT_SOURCE_DIR}/testobject.h)
set_tests_properties(qrosstest_rejects_unknown_files PROPERTIES WILL_FAIL TRUE)

if(QROSS_WITH_JAVASCRIPT)
    add_executable(tst_javascript tst_javascript.cpp)
    target_link_libraries(tst_javascript PRIVATE Qross::Core Qt6::Qml Qt6::Test)
    add_test(NAME javascript COMMAND tst_javascript)
    qross_set_test_environment(javascript)

    if(QROSS_JAVASCRIPT_WIDGETS)
        add_executable(tst_javascriptwidgets tst_javascriptwidgets.cpp)
        target_link_libraries(tst_javascriptwidgets PRIVATE Qross::Core Qt6::Widgets Qt6::Test)
        add_test(NAME javascript_widgets COMMAND tst_javascriptwidgets)
        qross_set_test_environment(javascript_widgets)
    endif()

    qross_add_script_test(javascript_unittest ${CMAKE_CURRENT_SOURCE_DIR}/unittest.js)
endif()

if(QROSS_WITH_PYTHON)
    add_executable(tst_python tst_python.cpp)
    target_link_libraries(tst_python PRIVATE Qross::Core Qt6::Test)
    # Each once more with the setting of the Manager that has Python print the exceptions that nothing catches.
    foreach(name python python_printing)
        add_test(NAME ${name} COMMAND tst_python)
        qross_set_test_environment(${name})
    endforeach()
    set_property(TEST python_printing APPEND PROPERTY ENVIRONMENT "QROSS_TEST_PRINTING=1")

    # One process for each of the Qt bindings and one for both; each skips its tests where the binding is not installed.
    add_executable(tst_pythonbindings tst_pythonbindings.cpp)
    target_link_libraries(tst_pythonbindings PRIVATE Qross::Core Qt6::Widgets Qt6::Test)
    foreach(binding PySide6 PyQt6 both)
        string(TOLOWER python_${binding} name)
        add_test(NAME ${name} COMMAND tst_pythonbindings)
        qross_set_test_environment(${name})
        set_property(TEST ${name} APPEND PROPERTY ENVIRONMENT "QROSS_TEST_BINDING=${binding}")
    endforeach()
    foreach(binding PySide6 PyQt6)
        string(TOLOWER python_${binding}_printing name)
        add_test(NAME ${name} COMMAND tst_pythonbindings)
        qross_set_test_environment(${name})
        set_property(TEST ${name} APPEND PROPERTY ENVIRONMENT "QROSS_TEST_BINDING=${binding};QROSS_TEST_PRINTING=1")
    endforeach()

    qross_add_script_test(python_unittest ${CMAKE_CURRENT_SOURCE_DIR}/unittest.py)
    # The script ends the process where the settings leave that to Python, so what it printed is what counts.
    qross_add_script_test(python_exit_obeyed ${CMAKE_CURRENT_SOURCE_DIR}/exit.py)
    set_property(TEST python_exit_obeyed APPEND PROPERTY ENVIRONMENT "QROSS_TEST_EXIT=obeyed")
    set_tests_properties(python_exit_obeyed PROPERTIES
        PASS_REGULAR_EXPRESSION "about to exit"
        FAIL_REGULAR_EXPRESSION "still running"
        SKIP_REGULAR_EXPRESSION "no ctypes here"
    )
    qross_add_exit_test(python_exit_hook qross${SHLIB_SUFFIX} ${CMAKE_CURRENT_SOURCE_DIR}/exithook.py "exit hook sees [a-z, ]*python")
    qross_add_exit_test(python_exit_hook_with_static_manager qrossstatic ${CMAKE_CURRENT_SOURCE_DIR}/exithook.py "exit hook sees [a-z, ]*python")
endif()

if(QROSS_WITH_RUBY)
    add_executable(tst_ruby tst_ruby.cpp)
    target_link_libraries(tst_ruby PRIVATE Qross::Core Qt6::Test)
    add_test(NAME ruby COMMAND tst_ruby)
    qross_set_test_environment(ruby)

    add_executable(tst_rubysignals tst_rubysignals.cpp)
    target_link_libraries(tst_rubysignals PRIVATE Qross::Core Qt6::Test)
    add_test(NAME ruby_crash_signals COMMAND tst_rubysignals)
    qross_set_test_environment(ruby_crash_signals)

    qross_add_script_test(ruby_unittest ${CMAKE_CURRENT_SOURCE_DIR}/unittest.rb)
    qross_add_exit_test(ruby_exit_hook qross${SHLIB_SUFFIX} ${CMAKE_CURRENT_SOURCE_DIR}/exithook.rb "exit hook sees [a-z, ]*ruby")
    qross_add_exit_test(ruby_exit_hook_with_static_manager qrossstatic ${CMAKE_CURRENT_SOURCE_DIR}/exithook.rb "exit hook sees [a-z, ]*ruby")
endif()
