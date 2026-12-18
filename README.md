# Qross

Qross embeds scripting into Qt 6 applications. The application publishes
QObjects, and scripts in JavaScript, Python or Ruby call their slots and
invokables, read and write their properties, connect to their signals and
use their enums, all through the metaobject system. The C++ side needs no
binding generator and no dependency on Qross: any QObject will do.

Qross is a fork of KDE's Kross with the KDE parts removed. It depends on
Qt only.

## Backends

| Language   | Interpreter name | Files           | Built on                |
| ---------- | ---------------- | --------------- | ----------------------- |
| JavaScript | `javascript`     | `*.js`, `*.es`  | QQmlEngine              |
| Python     | `python`         | `*.py`          | CPython 3.12 or later   |
| Ruby       | `ruby`           | `*.rb`          | Ruby 3.2 or later       |

`qtscript` is still accepted as a name for the JavaScript backend. Each
backend is a plugin loaded on first use, so an application pays only for
the languages its scripts use, and each can be left out of the build with
the matching option: `QROSS_WITH_JAVASCRIPT`, `QROSS_WITH_PYTHON`,
`QROSS_WITH_RUBY`.

## Building

Qross needs CMake 4.3, a C++26 compiler (GCC 16 is the one it is
developed and tested with), Qt 6.8 or later with Core, Gui, Widgets
and Test, plus Qml for the JavaScript backend, the Python 3.12 embedding
development files for the Python backend and Ruby 3.2 for the Ruby backend.
Where Qt UiTools is installed, JavaScript scripts can also make widgets;
`QROSS_JAVASCRIPT_WIDGETS` decides.
An application including the headers needs C++23: `Qross::Core` requires
it of whatever links it when Qross is built as a subdirectory, and a
pkg-config user sets the standard themselves.

    cmake -S src/qross -B build -G Ninja
    cmake --build build
    ctest --test-dir build

Installing provides:

- `libqrosscore-qt6`, the headers under `qross/core/` and the pkg-config
  file `qrosscore`;
- the backend plugins `qrossjs-qt6`, `qrosspython-qt6` and `qrossruby-qt6`
  in the library directory;
- `qross-qt6`, which runs the script files named on its command line with
  the backend their extension selects.

Plugins are looked up in the directories listed in `QROSS_PLUGIN_PATH`,
then in the installation's library directory, then in Qt's library paths.
The `Manager` only looks for the files; a plugin is loaded when a script
first needs its interpreter, and if it does not load, that script fails
with the reason. The tests of a build tree point the variable at its
`plugins/` directory.

The `examples` directory has small hosts with the scripts they run, from
one published object to a host for plugins in any of the languages. The
tests run them, so they are code that works.

## From the application

```cpp
#include <qross/core/manager.h>
#include <qross/core/script.h>

Qross::Manager manager;
// Visible to every script of this manager, under its object name.
manager.addObject(document);

Qross::Script greeter(manager, {
    .source = Qross::Code { "def greet(name):\n    return 'hello ' + name + ' from ' + Document.title\n", QStringLiteral("greeter") },
    .interpreter = QStringLiteral("python"),
    // Visible to this script only; a script function named like one of
    // the view's signals is connected to it after each run.
    .objects = { { view, QStringLiteral("View"), Qross::AutoConnectSignals } },
});

if (const auto result = greeter.run(); !result)
    qWarning() << result.error().message << "at line" << result.error().line;
const QVariant greeting = greeter.call(QStringLiteral("greet"), { QStringLiteral("world") }).value_or(QVariant());
```

The `Manager` belongs to the application, which creates it, passes it to
every `Script` and destroys it before `main()` returns, while the objects
the scripts use are still alive. Its destructor shuts the interpreters
down, which runs the exit hooks of the scripts, `atexit` functions and
`at_exit` blocks, and flushes their output; left to static destruction,
the hooks would run when statics of Qt and of the application may be gone
already. A script that outlives its `Manager` reports an error when used.
Managers can exist side by side, each with its own objects and type
handlers, but Python and Ruby are one runtime per process: each serves
one `Manager` at a time and does not start again once that one is gone.

A `Script` is built from a `Config`: a `File` or `Code` source, the
interpreter (deduced from the file extension when left empty), the
options and the objects the script sees. `run()` runs the source afresh
each time, reading a `File` again; afterwards `call()` calls a function
the script defined, `evaluate()` runs code in the script's context and
`functionNames()` lists the functions the script defined. `call()` also
takes what else the script holds that can be called, such as a class or
an imported function in Python;
`functionNames(Script::Functions::Callable)` lists those too.
`run()`, `call()` and `evaluate()` return `std::expected`, with an
`Error` carrying the message, the trace and the line; `error()` keeps
the latest one. `reset()` drops the state of the runs so far. Objects
can be added with `addObject()` between runs; everything else is fixed
at construction.

Slots and properties exchange the Qt value types, containers of them,
pointers to QObjects and `Qross::Object::Ptr`. The latter carries a
script object, such as a Python instance or a Ruby object, into C++, where
`callMethod()` calls its methods. Handed back to a Python or Ruby script,
it is the same object again; JavaScript gets a value whose `value()` is
the object, since the QML engine substitutes nothing else for a C++
type. For return types the metatype system cannot convert,
such as pointers to classes that are not QObjects, a `MetaTypeHandler`
registered with the `Manager` of the script produces something it can
use, usually a QObject implementing `WrapperInterface` so that it
unwraps on the way back. A wrapper names the type it wraps and unwraps
only where a parameter has exactly that type.

## From the scripts

Scripts see the script as `self`, the manager as `Qross` and every
published object under its name. Slots, invokables and signals are
methods, calling a signal emits it, properties are attributes and enum
keys are attributes of the object. Given a `Player` with a `volume`
property, a `play(QString)` slot and a `finished(int)` signal:

```js
Player.volume = 50;
Player.play("song.ogg");
Player.finished.connect(function(code) { Player.play("next.ogg"); });
```

```python
Player.volume = 50
Player.play("song.ogg")
Player.finished.connect(lambda code: Player.play("next.ogg"))
```

```ruby
Player.volume = 50
Player.play("song.ogg")
Player.connect(:finished) { |code| Player.play("next.ogg") }
```

A function defined at the top level of the script and named like a signal
of an object published with `AutoConnectSignals` is connected to that
signal once the script has run, in all three languages. It has to be a
function of the script, one that `functionNames()` lists: a Python class
or import of that name is not connected. The connections a
script makes, by either route, last until its next run or its destruction,
and the script can undo either kind earlier with the `disconnect()` of its
language. JavaScript differs in two respects. Qt ties a connection made
with JavaScript's own `connect()` to the sender, so past that point it
calls nothing but stays on the sender until that is destroyed. And an
automatic connection to an object on another thread cannot be undone from
the script.

| C++                       | JavaScript                        | Python                 | Ruby                      |
| ------------------------- | --------------------------------- | ---------------------- | ------------------------- |
| QString                   | string                            | str                    | String                    |
| QUrl, QColor              | string in, object with toString() out | str                | String                    |
| QByteArray                | ArrayBuffer                       | bytes                  | String, binary encoding   |
| QVariantList, QStringList | Array                             | list                   | Array                     |
| QVariantMap               | object                            | dict                   | Hash                      |
| QSize, QPoint, QRect      | object with x, y, width, height   | tuple                  | Array of numbers          |
| QDateTime, QDate, QTime   | Date                              | datetime, date, time   | Time, Date, ISO string    |
| QObject*                  | wrapper                           | wrapper                | wrapper                   |
| Qross::Object::Ptr        | value whose value() is the object | the script object      | the script object         |
| any other value type      | opaque value                      | qross.Variant          | Qross::Variant            |

A `str` with a lone surrogate, as `os.fsdecode()` leaves for a byte that
is not UTF-8, keeps it in the `QString` and gets it back.

A `QDateTime` in local time is a naive `datetime` in Python and a local
`Time` in Ruby, and comes back as one; any other `QDateTime` carries its
offset from UTC both ways. An offset Qt cannot hold, beyond sixteen hours
or, in Python, with a fraction of a second, arrives as UTC at the same
instant.

Python and Ruby refuse a number that the integer parameter or property
it is passed for cannot hold, with `OverflowError` and `RangeError`,
rather than let it wrap around.

A value of any other type, such as a QFont or a type of the
application, reaches a script as an opaque value. The script cannot look
into it, but can keep it and pass it back, where C++ finds the value
again. In Python and Ruby it is a `qross.Variant` or `Qross::Variant`,
which also answers `typeName()` and compares with `==`. A Python script
that imports `qross` finds the types of what it is handed there:
`qross.QObject`, `qross.Method` and `qross.Variant`.

A pointer to something that is no QObject is not such a value: nothing
could tell a script when it dangles. Python and Ruby refuse one with
`TypeError` unless a type handler of the `Manager` makes something of
it. The JavaScript engine holds it like a value, so there the
application has to keep alive what it points to.

Python scripts can use PySide6 or PyQt6 next to Qross, provided the
binding runs on the Qt of the application, as the packages of a
distribution do. Qross links neither and looks for one only once a script
has imported it. From then on:

- an object of the binding that a script passes to a slot arrives as the
  QObject or the value it stands for, or as a pointer to that value
  where the slot takes one, and an enum member as its number;
- a value that would otherwise come in a `qross.Variant` arrives as an
  object of the binding, a QFont as `QtGui.QFont`, and that in every
  script of the process, since they share the interpreter;
- a QObject stays a wrapper of Qross until the script casts it:

```python
import qross
from PySide6 import QtWidgets

window = qross.cast(Window, QtWidgets.QWidget)
label = QtWidgets.QLabel("hello", window)
```

`qross.cast()` gives the same C++ object as an instance of the class,
or of the class of the binding nearest to the object's own, and the
value of a `qross.Variant` as a copy. With both bindings loaded, values
arrive as objects of PySide6. What a cast made raises `RuntimeError`
once C++ has deleted the object, as the wrappers of Qross do, and until
then Qross holds on to it, so that a handler connected through it is not
lost to Python's collector.

What a script does with a binding stays in the application: a signal it
connected, a widget it gave a parent. All of that calls into Python when
it is used or destroyed, so once a script has loaded a binding, Python is
left running when the `Manager` goes. The scripts still get what shutting
Python down does for them: their threads are waited for, their exit hooks
run, what they left unreachable is collected and their output is written
out. Python serves no further `Manager`.

Code of a script that a binding calls from C++, a handler of a signal
or a method that overrides a virtual one, has nobody to raise to. PyQt6
ends the application for an exception in such code as long as
`sys.excepthook` is the one Python starts with, and PySide6 prints it.
In the Python that Qross starts, the hook is one of Qross, and the
application goes on with either binding. The exception is logged with
its traceback as a warning of the application, as one in a handler that
Qross calls itself is. An application that wants Python to print both
kinds to its `sys.stderr` instead says so in the `Settings` its `Manager`
is made with:

```cpp
Qross::Manager manager({ .python = { .uncaught = Qross::PythonSettings::Uncaught::Printed } });
```

A script can set a hook of its own, and an application that runs Python
itself keeps the one it has.

`sys.exit()` is an exception like any other wherever Qross is the one to
see it: at the top level of a script it is the error of the run, in a
handler that Qross calls it is reported as above. In code that a binding
calls, Python sees it first and would end the application, with either
binding. Qross therefore starts Python with its setting for staying up,
the one behind `python -i`, and the exit is reported like any other
exception; the price is that scripts read 1 from `sys.flags.inspect`. An
application that would rather have Python end it says so:

```cpp
Qross::Manager manager({ .python = { .exit = Qross::PythonSettings::Exit::Obeyed } });
```

Objects stay owned by the application; a wrapper of an object that has
been deleted raises an error when used. In Python and Ruby a wrapper also
answers `className()`, `property(name)`, `setProperty(name, value)` and
`children()`, each of which gives way to a member of the object with the
same name. The JavaScript engine follows the QML ownership rules, so a
parentless QObject returned from a slot becomes garbage-collectable by
the engine unless it is given a parent or `QJSEngine::CppOwnership`.

A script runs on the thread that calls its `run()`, `call()` or
`evaluate()`. Python callables can be called from any thread. Ruby runs
only on the thread that started it, and signals emitted elsewhere reach
their Ruby handlers through that thread's event loop. JavaScript engines
must stay on their thread: automatically connected handlers are called
there, but one connected with `connect()` is called on the thread of the
sender, which therefore has to be the engine's.

A script that recurses through the application, say with a handler that
calls a slot which emits the signal again, is stopped as recursion within
the language is: by `RecursionError` in Python, `RangeError` in JavaScript
and `SystemStackError` in Ruby, and the application goes on. Ruby has no
such check of its own for the stack of the machine, so Qross makes it, on
Linux so far.

Ruby installs signal handlers when it starts. Qross hands those for
SIGINT, SIGTERM and their like back to the application at once. Ruby
keeps its handlers for SIGSEGV, SIGBUS and SIGILL: they report a crash,
and SIGSEGV is how Ruby notices that code of its own, such as `inspect`
on a deeply nested array, has used up the stack, which it then turns
into `SystemStackError`. An application with a crash handler of its own
keeps that one by switching Ruby's off in the `Settings` its `Manager` is
made with:

```cpp
Qross::Manager manager({ .ruby = { .crashHandlers = false } });
```

Such code of Ruby's own then ends the process, whereas recursion in the
script or through the application is still stopped.

The JavaScript backend imports QtQml into every engine, which makes
QModelIndex and its relatives usable from scripts; `.options = {
.javascript = { .qml = false } }` in the script's `Config` turns that
off. The options have a member for each language that offers a choice,
and a script reads the one of its own language, so the same options can
go into every `Config` whatever language the script is in.

With `.javascript = { .widgets = true }` a JavaScript script can make
widgets, provided the application is a QApplication and the script runs
on its thread:

```js
var window = new QWidget();
var layout = new QVBoxLayout(window);
var name = new QLineEdit(window);
var close = new QPushButton(window);
close.text = "Close";
close.clicked.connect(window.close);
window.show();
```

There is a constructor for each widget class that QUiLoader has built
in, and for `QVBoxLayout`, `QHBoxLayout`, `QGridLayout` and `QFormLayout`.
A widget made for a parent that has a layout takes its place in it;
`addWidget()`, `addLayout()` and, in a form, `addRow()` place the rest.
`loadUi(file, parent)` loads a form made with Qt Designer, a relative
file from the directory of the script, and `findChild(object, name)`
finds the objects inside it. Everything a script makes this way goes
with its next run or with the script, also what it put into a window of
the application, so that a script run again does not find its own
leftovers there. It is out of the windows at once and deleted when
control is back in the event loop: a button of the script may be what
made the application run the script again. What has no parent belongs
to the engine, like any parentless object a slot returns, and goes as
soon as the script no longer refers to it.

## Status

The API around `Script` and `Manager` was redesigned in this cycle;
CHANGES lists what moved. The last tagged release, 0.3.2, is the Qt 4
and Qt 5 code base.

Qross is distributed under the GNU Lesser General Public License,
version 2.0 or later.
