/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include <qross/core/manager.h>
#include <qross/core/script.h>
#include <memory>
#include <optional>
#include <QtCore/QRegularExpression>
#include <QtCore/QStringListModel>
#include <QtGui/QFont>
#include <QtTest/QTest>
#include <QtWidgets/QLabel>

/// A type no binding has a class for.
struct Token
{
    int number;
};
Q_DECLARE_METATYPE(Token)

class Host : public QObject
{
    Q_OBJECT

    QStringListModel m_model { QStringList({ QStringLiteral("alpha"), QStringLiteral("beta") }), this };
    QVariantList m_seen;
public:
    QVariantList seen() const { return m_seen; }
public Q_SLOTS:
    QFont font() { return QFont(QStringLiteral("Courier"), 11); }
    QString family(const QFont& font) { return font.family(); }
    void enlarge(QFont* font) { font->setPointSize(font->pointSize() + 1); }
    QModelIndex index(int row) { return m_model.index(row, 0); }
    int row(const QModelIndex& index) { return index.row(); }
    QVariantList fonts() { return { QVariant(font()), 7 }; }
    Token token() { return { 7 }; }
    void see(const QVariant& value) { m_seen << value; }
    QString name(QObject* object) { return object ? object->objectName() : QStringLiteral("null"); }
    QString text(QLabel* label) { return label ? label->text() : QStringLiteral("null"); }
    QObject* same(QObject* object) { return object; }
    QObject* make() { return new QLabel(QStringLiteral("made by the host")); }
    void drop(QObject* object) { delete object; }
    int orientation(Qt::Orientation orientation) { return int(orientation); }
    int number(int value) { return value; }
};

/**
 * The way between Qross and one of the Qt bindings for Python, named by
 * QROSS_TEST_BINDING: a process loads one, or both for the question which
 * of them values arrive in. Everything is skipped where the binding is not
 * installed. With QROSS_TEST_PRINTING set, the Manager has Python print
 * the exceptions that nothing catches.
 */
class tst_PythonBindings : public QObject
{
    Q_OBJECT

    const QByteArray m_binding = qgetenv("QROSS_TEST_BINDING");
    const bool m_printing = qEnvironmentVariableIsSet("QROSS_TEST_PRINTING");
    std::optional<Qross::Manager> m_manager { std::in_place, Qross::Settings { .python = { .uncaught = m_printing ? Qross::PythonSettings::Uncaught::Printed : Qross::PythonSettings::Uncaught::Logged } } };
    Host m_host;
    QLabel m_label { QStringLiteral("host label") };
    bool m_available = false;

    bool both() const { return m_binding == "both"; }
    QByteArray package() const { return both() ? QByteArrayLiteral("PySide6") : m_binding; }

    /// \p code with every $B replaced by the package of the binding.
    std::unique_ptr<Qross::Script> run(QByteArray code)
    {
        code.replace("$B", package());
        auto script = std::make_unique<Qross::Script>(*m_manager, Qross::Config { .source = Qross::Code { code, QStringLiteral("tst") }, .interpreter = QStringLiteral("python") });
        (void)script->run();
        return script;
    }

    static QByteArray describe(const Qross::Script& script)
    {
        return script.error() ? script.error()->toString().toUtf8() : QByteArray();
    }

    static QVariantList allTrue(int count)
    {
        return QVariantList(count, true);
    }
private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY2(m_binding == "PySide6" || m_binding == "PyQt6" || both(), "QROSS_TEST_BINDING names PySide6, PyQt6 or both");
        m_host.setObjectName(QStringLiteral("Local"));
        m_manager->addObject(&m_host);
        m_manager->addObject(&m_label, QStringLiteral("Label"));
    }

    void handsOutHandlesUntilABindingIsLoaded()
    {
        // The first script of the process: what a value arrives as changes with the import.
        const auto script = run(R"py(
import qross

before = Local.font()
early = type(before) is qross.Variant and before.typeName() == 'QFont'
try:
    from $B import QtCore, QtGui, QtWidgets
    available = True
except ImportError:
    available = False

if available:
    after = Local.font()
    cast = qross.cast(before, QtGui.QFont)
    index = Local.index(1)
    checks = [
        type(after) is QtGui.QFont,
        after.family() == 'Courier' and after.pointSize() == 11,
        type(cast) is QtGui.QFont and cast.family() == 'Courier',
        Local.family(after) == 'Courier',
        Local.family(before) == 'Courier',
        type(index) is QtCore.QModelIndex and index.row() == 1,
        Local.row(index) == 1,
        [type(item) for item in Local.fonts()] == [QtGui.QFont, int],
        type(Local.token()) is qross.Variant,
    ]
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("early")->toBool(), true);
        m_available = script->evaluate("available")->toBool();
        if (!m_available)
            QSKIP(qPrintable(QStringLiteral("%1 is not installed").arg(QString::fromLatin1(package()))));
        QCOMPARE(script->evaluate("checks")->toList(), allTrue(9));
    }

    void takesValuesOfTheBinding()
    {
        if (!m_available)
            QSKIP("No binding");
        const auto script = run(R"py(
from $B import QtCore, QtGui

class Mine(QtGui.QFont):
    pass

font = QtGui.QFont('Helvetica', 14)
Local.enlarge(font)
model = QtCore.QStringListModel(['a', 'b', 'c'])
checks = [
    font.pointSize() == 15,
    Local.family(font) == 'Helvetica',
    Local.family(Mine('Times', 9)) == 'Times',
    Local.row(model.index(2, 0)) == 2,
    Local.orientation(QtCore.Qt.Orientation.Vertical) == 2,
    Local.number(QtCore.Qt.AlignmentFlag.AlignRight) == 2,
]
Local.see(font)
Local.see([Mine('Times', 9), QtCore.Qt.Orientation.Vertical])

refused = []
for attempt in (lambda: Local.row(font), lambda: Local.family(QtCore.QObject())):
    try:
        attempt()
    except TypeError as error:
        refused.append(str(error))
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("checks")->toList(), allTrue(6));
        QCOMPARE(script->evaluate("refused")->toStringList(), QStringList({ QStringLiteral("cannot pass a QFont as QModelIndex"), QStringLiteral("cannot pass a QObject as QFont") }));

        const QVariantList seen = m_host.seen();
        QCOMPARE(seen.size(), 2);
        QCOMPARE(seen.at(0).metaType(), QMetaType::fromType<QFont>());
        QCOMPARE(seen.at(0).value<QFont>().family(), QStringLiteral("Helvetica"));
        QCOMPARE(seen.at(1).toList().value(0).value<QFont>().family(), QStringLiteral("Times"));
        QCOMPARE(seen.at(1).toList().value(1).toInt(), int(Qt::Vertical));
    }

    void takesObjectsOfTheBinding()
    {
        if (!m_available)
            QSKIP("No binding");
        const auto script = run(R"py(
import qross
from $B import QtCore, QtWidgets

thing = QtCore.QObject()
thing.setObjectName('thing')
label = QtWidgets.QLabel('made in Python')
back = Local.same(thing)
checks = [
    Local.name(thing) == 'thing',
    Local.text(label) == 'made in Python',
    type(back) is qross.QObject and back.objectName == 'thing',
    qross.cast(back, QtCore.QObject) is thing,
]

refused = []
try:
    Local.text(thing)
except TypeError as error:
    refused.append(str(error))

gone = QtCore.QObject()
if '$B' == 'PySide6':
    import shiboken6
    shiboken6.delete(gone)
else:
    from PyQt6 import sip
    sip.delete(gone)
try:
    Local.name(gone)
except RuntimeError as error:
    refused.append(str(error))
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("checks")->toList(), allTrue(4));
        QCOMPARE(script->evaluate("refused")->toStringList(), QStringList({ QStringLiteral("expected QLabel*, got QObject"), QStringLiteral("the C++ object of this QObject has been deleted") }));
    }

    void castsObjectsToTheBinding()
    {
        if (!m_available)
            QSKIP("No binding");
        const auto script = run(R"py(
import qross
from $B import QtCore, QtGui, QtWidgets

class Mine(QtWidgets.QLabel):
    pass

label = qross.cast(Label, QtWidgets.QLabel)
made = Local.make()
general = qross.cast(made, QtCore.QObject)
checks = [
    type(label) is QtWidgets.QLabel,
    label.text() == 'host label',
    qross.cast(Label, QtWidgets.QWidget) is label,
    qross.cast(label, QtWidgets.QLabel) is label,
    type(general) is QtWidgets.QLabel,
    qross.cast(made, QtWidgets.QLabel) is general,
    type(qross.cast(Local, QtCore.QObject)) is QtCore.QObject,
]
label.setText('changed from Python')
Local.drop(made)

refused = []
attempts = (
    lambda: qross.cast(Label, QtGui.QFont),
    lambda: qross.cast(Local, QtWidgets.QWidget),
    lambda: qross.cast(Local.token(), QtGui.QFont),
    lambda: qross.cast(Label, Mine),
    lambda: qross.cast(Label, int),
    lambda: qross.cast(7, QtCore.QObject),
)
for attempt in attempts:
    try:
        attempt()
    except TypeError as error:
        refused.append(str(error))
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("checks")->toList(), allTrue(7));
        QCOMPARE(m_label.text(), QStringLiteral("changed from Python"));
        const QString noClass = QStringLiteral("cast() expects a class of PySide6 or PyQt6, once a script has imported it");
        const QStringList expected {
            QStringLiteral("a QLabel is no QFont"),
            QStringLiteral("a Host is no QWidget"),
            QStringLiteral("a Token is no QFont"),
            noClass,
            noClass,
            QStringLiteral("cast() expects an object or a value that Qross handed out, not int"),
        };
        QCOMPARE(script->evaluate("refused")->toStringList(), expected);
    }

    void noticesObjectsThatAreDeleted()
    {
        if (!m_available)
            QSKIP("No binding");
        const auto script = run(R"py(
import gc
import qross
from $B import QtWidgets

made = Local.make()
label = qross.cast(made, QtWidgets.QLabel)
text = label.text()
Local.drop(made)
try:
    label.text()
    noticed = False
except RuntimeError:
    noticed = True

# What a cast made may be gone before its object is.
other = Local.make()
qross.cast(other, QtWidgets.QLabel)
gc.collect()
again = qross.cast(other, QtWidgets.QLabel)
Local.drop(other)
try:
    again.text()
    noticedAgain = False
except RuntimeError:
    noticedAgain = True
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("text")->toString(), QStringLiteral("made by the host"));
        QCOMPARE(script->evaluate("noticed")->toBool(), true);
        QCOMPARE(script->evaluate("noticedAgain")->toBool(), true);
    }

    void keepsWhatACastMade()
    {
        if (!m_available)
            QSKIP("No binding");
        QWidget panel;
        m_manager->addObject(&panel, QStringLiteral("Panel"));
        // The handler is all that refers to what the cast made, and the collector runs.
        const auto script = run(R"py(
import gc
import qross
from $B import QtWidgets

def connect():
    panel = qross.cast(Panel, QtWidgets.QWidget)
    panel.windowTitleChanged.connect(lambda title, see=Local.see, panel=panel: see('title ' + title))

connect()
gc.collect()
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        const qsizetype seen = m_host.seen().size();
        panel.setWindowTitle(QStringLiteral("set"));
        QCOMPARE(m_host.seen().mid(seen), QVariantList({ QStringLiteral("title set") }));
        m_manager->removeObject(QStringLiteral("Panel"));
    }

    void survivesCodeOfTheBindingThatRaises()
    {
        if (!m_available)
            QSKIP("No binding");
        QWidget panel;
        m_manager->addObject(&panel, QStringLiteral("Panel"));
        const auto script = run(R"py(
import io
import sys
import qross
from $B import QtCore, QtWidgets

shown = io.StringIO()
stderr, sys.stderr = sys.stderr, shown
panel = qross.cast(Panel, QtWidgets.QWidget)

def bad(title):
    Local.see('bad ' + title)
    raise RuntimeError('raised for ' + title)

panel.windowTitleChanged.connect(bad)
panel.windowTitleChanged.connect(lambda title: Local.see('good ' + title))

class Watcher(QtCore.QObject):
    def eventFilter(self, watched, event):
        if event.type() == QtCore.QEvent.Type.User:
            Local.see('filter')
            raise RuntimeError('raised in a filter')
        return False

watcher = Watcher()
panel.installEventFilter(watcher)

def printed():
    sys.stderr = stderr
    return shown.getvalue()
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        const qsizetype seen = m_host.seen().size();

        // A handler of a signal and a method that overrides a virtual one, both called by the binding from C++.
        // PyQt6 ends the process for an exception in either while sys.excepthook is the one Python starts with,
        // and PySide6 prints it. With the hook of Qross it is what the Manager asked for with either binding: a
        // warning, as in a handler that Qross calls, or what Python prints.
        if (m_printing)
            QTest::failOnWarning();
        for (const QString& title : { QStringLiteral("one"), QStringLiteral("two") })
        {
            if (!m_printing)
                QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^Qross: \"RuntimeError: raised for %1.nTraceback .* in bad").arg(title)));
            panel.setWindowTitle(title);
        }
        if (!m_printing)
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^Qross: \"RuntimeError: raised in a filter.nTraceback .* in eventFilter")));
        QEvent event(QEvent::User);
        QCoreApplication::sendEvent(&panel, &event);

        const QVariantList expected { QStringLiteral("bad one"), QStringLiteral("good one"), QStringLiteral("bad two"), QStringLiteral("good two"), QStringLiteral("filter") };
        QCOMPARE(m_host.seen().mid(seen), expected);

        const auto printed = script->call(QStringLiteral("printed"));
        QVERIFY2(printed, describe(*script).constData());
        const QRegularExpression tracebacks(QStringLiteral("^Traceback .* in bad\\n.*RuntimeError: raised for one\\nTraceback .*RuntimeError: raised for two\\nTraceback .* in eventFilter\\n.*RuntimeError: raised in a filter\\n$"), QRegularExpression::DotMatchesEverythingOption);
        if (m_printing)
            QVERIFY2(tracebacks.match(printed->toString()).hasMatch(), qPrintable(printed->toString()));
        else
            QCOMPARE(printed->toString(), QString());
        m_manager->removeObject(QStringLiteral("Panel"));
    }

    void staysUpWhenCodeOfTheBindingExits()
    {
        if (!m_available)
            QSKIP("No binding");
        QWidget panel;
        m_manager->addObject(&panel, QStringLiteral("Panel"));
        const auto script = run(R"py(
import io
import sys
import qross
from $B import QtWidgets

shown = io.StringIO()
stderr, sys.stderr = sys.stderr, shown
panel = qross.cast(Panel, QtWidgets.QWidget)

def leave(title):
    Local.see('leaving for ' + title)
    sys.exit(3)

panel.windowTitleChanged.connect(leave)
panel.windowTitleChanged.connect(lambda title: Local.see('after ' + title))

def printed():
    sys.stderr = stderr
    return shown.getvalue()
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        const qsizetype seen = m_host.seen().size();

        // Python ends the process for sys.exit() in a handler that a binding calls, with either binding, unless
        // it is set up to stay, which is the default of the Manager. The exit is then one more exception.
        if (m_printing)
            QTest::failOnWarning();
        else
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^Qross: \"SystemExit: 3.nTraceback .* in leave")));
        panel.setWindowTitle(QStringLiteral("now"));
        QCOMPARE(m_host.seen().mid(seen), QVariantList({ QStringLiteral("leaving for now"), QStringLiteral("after now") }));

        const auto printed = script->call(QStringLiteral("printed"));
        QVERIFY2(printed, describe(*script).constData());
        if (m_printing)
            QVERIFY2(printed->toString().startsWith(QStringLiteral("Traceback ")) && printed->toString().endsWith(QStringLiteral("SystemExit: 3\n")), qPrintable(printed->toString()));
        else
            QCOMPARE(printed->toString(), QString());
        m_manager->removeObject(QStringLiteral("Panel"));
    }

    void prefersPySide6WhenBothAreLoaded()
    {
        if (!m_available || !both())
            QSKIP("For the run with both bindings");
        const auto script = run(R"py(
try:
    from PyQt6 import QtGui as other
    available = True
except ImportError:
    available = False

if available:
    checks = [
        type(Local.font()).__module__ == 'PySide6.QtGui',
        Local.family(other.QFont('Arial', 8)) == 'Arial',
    ]
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        if (!script->evaluate("available")->toBool())
            QSKIP("PyQt6 is not installed");
        QCOMPARE(script->evaluate("checks")->toList(), allTrue(2));
    }

    void leavesPythonRunningForTheBinding()
    {
        // The last test: it ends the Manager, and Python with it as far as Qross goes.
        if (!m_available)
            QSKIP("No binding");
        QWidget window;
        m_manager->addObject(&window, QStringLiteral("Window"));
        auto script = run(R"py(
import atexit
import gc
import threading
import time
import qross
from $B import QtWidgets

window = qross.cast(Window, QtWidgets.QWidget)
window.windowTitleChanged.connect(lambda title, see=Local.see: see('heard ' + title))
label = QtWidgets.QLabel('made in Python', window)
atexit.register(lambda see=Local.see: see('exit hook'))

def work(see=Local.see):
    time.sleep(0.2)
    see('thread done')

threading.Thread(target=work).start()

class Tail:
    def __init__(self, see):
        self.see = see
        self.me = self

    def __del__(self):
        self.see('finalizer')

# Left unreachable in a cycle for the collector to find, which this script keeps from running by itself.
gc.disable()
Tail(Local.see)
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        script.reset();
        const qsizetype seen = m_host.seen().size();

        m_manager.reset();
        // What shutting Python down does for the scripts has happened, as it does without a binding: their
        // threads were waited for before their exit hooks ran, and what they left in a cycle was collected.
        const QVariantList done { QStringLiteral("thread done"), QStringLiteral("exit hook"), QStringLiteral("finalizer") };
        QCOMPARE(m_host.seen().mid(seen), done);

        // What the script connected through the binding is still served, although the collector has run and
        // nothing of the script refers to it any more, and the widget it made goes with the window at the end of
        // this function. Either would crash without Python.
        window.setWindowTitle(QStringLiteral("after the Manager"));
        QCOMPARE(m_host.seen().mid(seen + 3), QVariantList({ QStringLiteral("heard after the Manager") }));
        QCOMPARE(window.findChildren<QLabel*>().size(), 1);
    }
};

QTEST_MAIN(tst_PythonBindings)
#include "tst_pythonbindings.moc"
