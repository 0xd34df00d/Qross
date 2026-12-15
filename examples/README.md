# Examples

Each directory holds a small host program, `main.cpp`, and the scripts it
runs. Where the languages allow, there is one script for each of them, all
doing the same and all making the program print the text in
`expected.txt`. The tests of the build run every example that way
(`ctest -R example`), so what is shown here works.

After a build, run one by hand from the top of the source tree like this:

    QROSS_PLUGIN_PATH=build/plugins build/examples/example_hello examples/hello/hello.py

| Directory   | Shows                                                                                   | Scripts in |
| ----------- | --------------------------------------------------------------------------------------- | ---------- |
| `hello`     | An object published to a script: its slots, properties and enum keys                    | all three  |
| `signals`   | Connecting and disconnecting by hand, `AutoConnectSignals`, emitting a signal           | all three  |
| `models`    | A model of Qt published as it is; a QModelIndex passing through a script                | all three  |
| `callbacks` | C++ calling the methods of a script object and the functions a script defines           | all three  |
| `qml`       | `Qt.createQmlObject()` in the QML engine that runs JavaScript                           | JavaScript |
| `widgets`   | The `widgets` option: a window built by a script, part of it drawn in Qt Designer       | JavaScript |
| `bindings`  | PySide6 or PyQt6 next to Qross: `qross.cast()`, objects and values going both ways      | Python     |
| `plugins`   | A host for plugins in any language: an object per script, errors, calling what is there | one of each |

`widgets` is built where the JavaScript backend has widgets
(`QROSS_JAVASCRIPT_WIDGETS`), and takes `show` as a second argument to
leave its window open. `bindings` needs PySide6 or PyQt6 on the Qt of the
build and is skipped by the tests without one. `plugins` takes the
directory of its plugins and needs all three backends.
