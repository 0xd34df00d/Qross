/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include <qross/core/context.h>
#include <qross/core/manager.h>
#include <qross/core/metafunction.h>
#include <qross/core/object.h>
#include <qross/core/script.h>
#include <qross/core/wrapperinterface.h>
#include <functional>
#include <algorithm>
#include <optional>
#include <thread>
#include <vector>
#include <QtCore/QCborValue>
#include <QtCore/QCoreApplication>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonValue>
#include <QtCore/QPoint>
#include <QtCore/QPointer>
#include <QtCore/QRect>
#include <QtCore/QRegularExpression>
#include <QtCore/QScopeGuard>
#include <QtCore/QSet>
#include <QtCore/QSize>
#include <QtCore/QStringListModel>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtTest/QTest>

struct ReentrantArgument
{
    Qross::Script* script;
};
Q_DECLARE_METATYPE(ReentrantArgument)

struct Token
{
    int number;
};
Q_DECLARE_METATYPE(Token)

struct Coin
{
    int value;
};
Q_DECLARE_METATYPE(Coin)

/// Converts to a list unless its height is negative.
struct Pile
{
    int height;
};
Q_DECLARE_METATYPE(Pile)

// Never defined, so that the metatype system does not know Opaque*.
struct Opaque;

class StandIn
    : public QObject
    , public Qross::WrapperInterface
{
    Q_OBJECT
public:
    QMetaType wrappedType() const override { return QMetaType::fromType<StandIn*>(); }
    void* wrappedObject() const override { return const_cast<StandIn*>(this); }
};

/// What the handler of the tests makes of a Coin.
class Purse
    : public QObject
    , public Qross::WrapperInterface
{
    Q_OBJECT

    Coin m_coin;
public:
    Purse(Coin coin, QObject* parent)
        : QObject(parent)
        , m_coin(coin)
    {
    }

    QMetaType wrappedType() const override { return QMetaType::fromType<Coin>(); }
    void* wrappedObject() const override { return const_cast<Coin*>(&m_coin); }
};

/// Wraps a Token, a type the tests register no handler for.
class Ticket
    : public QObject
    , public Qross::WrapperInterface
{
    Q_OBJECT

    Token m_token;
public:
    Ticket(Token token, QObject* parent)
        : QObject(parent)
        , m_token(token)
    {
    }

    QMetaType wrappedType() const override { return QMetaType::fromType<Token>(); }
    void* wrappedObject() const override { return const_cast<Token*>(&m_token); }
};

class Host : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList names READ names WRITE setNames)
    Q_PROPERTY(QVariant value MEMBER m_value)
    Q_PROPERTY(int number MEMBER m_number)

    Qross::Object::Ptr m_kept;
    QVariantList m_seen;
    QVariant m_value;
    int m_number = 17;
    std::function<QVariant()> m_task;
    int m_opaqueCalls = 0;
    QStringList m_names { QStringLiteral("alpha"), QStringLiteral("beta") };
    QStringListModel m_model { QStringList({ QStringLiteral("alpha"), QStringLiteral("beta") }), this };
    Token m_loose { 9 };
public:
    enum Mode
    {
        Fast = 1,
        Slow = 2
    };
    Q_ENUM(Mode)

    Qross::Object::Ptr kept() const { return m_kept; }
    void forget() { m_kept.reset(); }
    QVariantList seen() const { return m_seen; }
    void setTask(std::function<QVariant()> task) { m_task = std::move(task); }
    int opaqueCalls() const { return m_opaqueCalls; }
    QStringList names() const { return m_names; }
    void setNames(const QStringList& names) { m_names = names; }
    int listeners() const { return receivers(SIGNAL(fired(int))) + receivers(SIGNAL(named(QString))); }
Q_SIGNALS:
    void fired(int n);
    void named(const QString& name);
public Q_SLOTS:
    QObject* self() { return this; }
    void see(const QVariant& value) { m_seen << value; }
    QVariant perform() { return m_task ? m_task() : QVariant(); }
    Token token() { return { 7 }; }
    QAbstractItemModel* model() { return &m_model; }
    QModelIndex index(int row) { return m_model.index(row, 0); }
    int row(const QModelIndex& index) { return index.row(); }
    void keep(Qross::Object::Ptr object) { m_kept = object; }
    void drop(QObject* object) { delete object; }
    bool isNull(Qross::Object::Ptr object) { return object.isNull(); }
    Qross::Object::Ptr same(Qross::Object::Ptr object) { return object; }
    QVariant echo(const QVariant& value) { return value; }
    QJsonValue json(const QVariant& value) { return QJsonValue::fromVariant(value); }
    QJsonDocument document(const QVariant& value) { return QJsonDocument::fromVariant(value); }
    QCborValue cbor(const QVariant& value) { return QCborValue::fromVariant(value); }
    int integer(int value) { return value; }
    uint unsignedInteger(uint value) { return value; }
    short shortInteger(short value) { return value; }
    qlonglong signedLongLong(qlonglong value) { return value; }
    qulonglong unsignedLongLong(qulonglong value) { return value; }
    QList<int> integers(const QList<int>& values) { return values; }
    QList<int> distinct(const QSet<int>& values)
    {
        QList<int> sorted(values.cbegin(), values.cend());
        std::sort(sorted.begin(), sorted.end());
        return sorted;
    }
    QStringList words(const std::vector<QString>& values) { return QStringList(values.cbegin(), values.cend()); }
    Mode mode(Mode mode) { return mode; }
    QPoint point(const QPoint& value) { return value; }
    QSize size(const QSize& value) { return value; }
    QRect rect(const QRect& value) { return value; }
    QString text(const QString& value) { return value; }
    int rows(QAbstractItemModel* model) { return model ? model->rowCount() : -1; }
    Coin coin(int value) { return { value }; }
    Pile pile(int height) { return { height }; }
    int worth(Coin coin) { return coin.value; }
    int spend(Token token) { return token.number; }
    Token* loose() { return &m_loose; }
    QObject* ticket(int number) { return new Ticket({ number }, this); }
    void opaque(Opaque*) { ++m_opaqueCalls; }
    int either(Opaque*) { return ++m_opaqueCalls; }
    int either(int value) { return value; }
    QStringList methods(Qross::Object::Ptr object) { return object ? object->methodNames() : QStringList(); }
    QVariant call(Qross::Object::Ptr object, const QString& method, const QVariantList& args = QVariantList())
    {
        return object ? object->callMethod(method, args).value_or(QVariant()) : QVariant();
    }
};

/// A relay like those the backends make for the connections of scripts.
class Relay : public Qross::MetaFunction
{
public:
    using MetaFunction::MetaFunction;
protected:
    void callback(const QVariantList&) override { }
};

class tst_Python : public QObject
{
    Q_OBJECT

    Host m_global;
    std::optional<Qross::Manager> m_manager { std::in_place, settings() };

    /// The run with QROSS_TEST_PRINTING set has Python print the exceptions that nothing catches.
    static bool printing()
    {
        return qEnvironmentVariableIsSet("QROSS_TEST_PRINTING");
    }

    static Qross::Settings settings()
    {
        return { .python = { .uncaught = printing() ? Qross::PythonSettings::Uncaught::Printed : Qross::PythonSettings::Uncaught::Logged } };
    }

    std::unique_ptr<Qross::Script> run(const QByteArray& code, QObject* local = nullptr, Qross::ObjectOptions options = {})
    {
        Qross::Config config { .source = Qross::Code { code, QStringLiteral("tst") }, .interpreter = QStringLiteral("python") };
        if (local)
            config.objects << Qross::Published { local, QStringLiteral("Local"), options };
        auto script = std::make_unique<Qross::Script>(*m_manager, std::move(config));
        (void)script->run();
        return script;
    }

    static QByteArray describe(const Qross::Script& script)
    {
        return script.error() ? script.error()->toString().toUtf8() : QByteArray();
    }
private Q_SLOTS:
    void initTestCase()
    {
        m_global.setObjectName(QStringLiteral("Global"));
        m_manager->addObject(&m_global);
    }

    void loads()
    {
        QVERIFY(m_manager->interpreters().contains(QStringLiteral("python")));
        QCOMPARE(m_manager->interpreterNameForFile(QStringLiteral("dir/test.py")), QStringLiteral("python"));
        QVERIFY(m_manager->interpreter(QStringLiteral("python")));
    }

    void ignoresOptionsOfOtherLanguages()
    {
        Qross::Script script(*m_manager, { .source = Qross::Code { "answer = 42" }, .interpreter = QStringLiteral("python"), .options = { .javascript = { .qml = false } } });
        QVERIFY2(script.run(), describe(script).constData());
        QCOMPARE(script.evaluate("answer")->toInt(), 42);
    }

    void reportsSyntaxErrors()
    {
        const auto script = run("ok = 1\nif (");
        QVERIFY(script->error());
        QVERIFY2(script->error()->message.startsWith(QStringLiteral("SyntaxError")), qPrintable(script->error()->message));
        QCOMPARE(script->error()->line, 2);
    }

    void refusesSourceWithNulBytes()
    {
        const auto script = run(QByteArray("first = 1\0second = 2", 20));
        QVERIFY(script->error());
        QCOMPARE(script->error()->message, QStringLiteral("SyntaxError: source code string cannot contain null bytes"));
        const auto evaluated = script->evaluate(QByteArray("1\0 + 1", 6));
        QVERIFY(!evaluated);
        QCOMPARE(evaluated.error().message, QStringLiteral("SyntaxError: source code string cannot contain null bytes"));
        QCOMPARE(script->evaluate("1 + 1")->toInt(), 2);
    }

    void reportsExceptions()
    {
        const auto script = run(R"py(
def boom():
    raise ValueError('boom')

boom()
)py");
        QVERIFY(script->error());
        QCOMPARE(script->error()->message, QStringLiteral("ValueError: boom"));
        QCOMPARE(script->error()->line, 3);
        QVERIFY(script->error()->trace.contains(QStringLiteral("in boom")));
    }

    void reportsExceptionsNothingCatches()
    {
        // One in a handler, whose result nothing awaits, and one handed to the hook that Python calls for such an
        // exception, which is also what PyQt6 looks at before it ends the process for one.
        if (printing())
            QTest::failOnWarning();
        else
        {
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^Qross: \"RuntimeError: raised in a handler.nTraceback .* in handler")));
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^Qross: \"ValueError: boom.nTraceback .* in boom.*ValueError: boom\"$")));
        }
        Host local;
        const auto script = run(R"py(
import io
import sys

def boom():
    raise ValueError('boom')

def handler(n):
    raise RuntimeError('raised in a handler')

replaced = sys.excepthook is not sys.__excepthook__
shown = io.StringIO()
stderr, sys.stderr = sys.stderr, shown
try:
    Local.fired.connect(handler)
    Local.fired(1)
    try:
        boom()
    except ValueError:
        sys.excepthook(*sys.exc_info())
finally:
    sys.stderr = stderr
printed = shown.getvalue()
)py",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("replaced")->toBool(), true);

        const QString printed = script->evaluate("printed")->toString();
        if (!printing())
        {
            QCOMPARE(printed, QString());
            // The hook takes what need not be an exception, as it is free to be called by hand.
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^Qross: \"KeyError: no exception object\"$")));
            QVERIFY2(script->evaluate("sys.excepthook(KeyError, 'no exception object', None)"), describe(*script).constData());
            return;
        }
        const QRegularExpression tracebacks(QStringLiteral("^Traceback .* in handler\\n.*RuntimeError: raised in a handler\\nTraceback .* in boom\\n.*ValueError: boom\\n$"), QRegularExpression::DotMatchesEverythingOption);
        QVERIFY2(tracebacks.match(printed).hasMatch(), qPrintable(printed));
    }

    void listsFunctions()
    {
        const auto script = run(R"py(
import functools
import os
from os.path import join

def first():
    pass

second = lambda: 0

class Third:
    def method(self):
        pass

    def __call__(self):
        pass

fourth = Third().method
fifth = Third()

@functools.cache
def sixth():
    pass

seventh = functools.partial(first)
eighth = Global.self
not_a_function = 1
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        const QStringList defined { QStringLiteral("first"), QStringLiteral("second"), QStringLiteral("fourth"), QStringLiteral("fifth"), QStringLiteral("sixth") };
        QCOMPARE(script->functionNames(), defined);
        QCOMPARE(script->functionNames(Qross::Script::Functions::Defined), defined);
        const QStringList callable { QStringLiteral("join"), QStringLiteral("first"), QStringLiteral("second"), QStringLiteral("Third"), QStringLiteral("fourth"), QStringLiteral("fifth"), QStringLiteral("sixth"), QStringLiteral("seventh"), QStringLiteral("eighth") };
        QCOMPARE(script->functionNames(Qross::Script::Functions::Callable), callable);
        QCOMPARE(script->evaluate("self.functionNames(self.Callable)")->toStringList(), callable);
        QCOMPARE(script->evaluate("self.functionNames()")->toStringList(), defined);
        for (const QString& name : callable)
            QVERIFY2(name == QLatin1String("join") || script->call(name), qPrintable(name));
    }

    void listsFunctionsOfARenamedModule()
    {
        const auto script = run("__name__ = '__main__'\ndef renamed():\n    pass\n");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->functionNames(), QStringList { QStringLiteral("renamed") });
    }

    void listsFunctionsWhoseModuleRunsCode()
    {
        const auto script = run(R"py(
class Meddler:
    def __call__(self):
        pass

    @property
    def __module__(self):
        globals()['added_%d' % len(globals())] = lambda: 0
        raise RuntimeError('no module')

meddler = Meddler()

def good():
    pass
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->functionNames(), QStringList { QStringLiteral("good") });
        QVERIFY(!script->error());
        QCOMPARE(script->evaluate("1 + 1")->toInt(), 2);
    }

    void callsFunctions()
    {
        const auto script = run(R"py(
def add(a, b):
    return a + b

def same(x):
    return x

def nothing():
    pass
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->call(QStringLiteral("add"), { 40, 2 })->toInt(), 42);
        QCOMPARE(script->call(QStringLiteral("same"), { QStringLiteral("text") })->toString(), QStringLiteral("text"));
        const QVariantList list({ 1, QStringLiteral("a") });
        QCOMPARE(script->call(QStringLiteral("same"), { QVariant(list) })->toList(), list);
        const QVariantMap map({ { QStringLiteral("k"), 1 } });
        QCOMPARE(script->call(QStringLiteral("same"), { QVariant(map) })->toMap(), map);
        QVERIFY(!script->call(QStringLiteral("nothing"))->isValid());
        QVERIFY(!script->error());

        const auto failed = script->call(QStringLiteral("missing"));
        QVERIFY(!failed);
        QVERIFY(failed.error().message.contains(QStringLiteral("missing")));
    }

    void reportsExceptionsFromCalls()
    {
        const auto script = run(R"py(
def bad(x):
    raise TypeError('bad ' + str(x))
)py");
        const auto failed = script->call(QStringLiteral("bad"), { 1 });
        QVERIFY(!failed);
        QCOMPARE(failed.error().message, QStringLiteral("TypeError: bad 1"));
        QCOMPARE(failed.error().line, 3);
    }

    void evaluates()
    {
        const auto script = run("base = 40");
        QCOMPARE(script->evaluate("base + 2")->toInt(), 42);
        QVERIFY(!script->error());
        QVERIFY(!script->evaluate("None")->isValid());

        QVERIFY(!script->evaluate("extra = 5")->isValid());
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("extra")->toInt(), 5);

        const auto failed = script->evaluate("(");
        QVERIFY(!failed);
        QVERIFY(failed.error().message.startsWith(QStringLiteral("SyntaxError")));
    }

    void publishesObjects()
    {
        Host local;
        local.setObjectName(QStringLiteral("Local"));
        const auto script = run(R"py(
ok = (self.name() == 'tst'
      and 'python' in Qross.interpreters()
      and Global.objectName == 'Global'
      and Local.objectName == 'Local'
      and Global.self() == Global
      and Global.self() != Local
      and Global.Fast == 1 and Local.Slow == 2 and Global.self().Slow == 2
      and Global.className() == 'Host'
      and 'fired' in dir(Global))
)py",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QVERIFY(script->evaluate("ok")->toBool());
    }

    void connectsSignalsAutomatically()
    {
        Host local;
        const auto script = run(R"py(
got = None

def fired(n):
    global got
    got = n
)py",
            &local, Qross::AutoConnectSignals);
        QVERIFY2(!script->error(), describe(*script).constData());
        Q_EMIT local.fired(7);
        Q_EMIT local.named(QStringLiteral("ignored"));
        QCOMPARE(script->evaluate("got")->toInt(), 7);
    }

    void connectsSignalsToFunctionsOfTheScriptOnly()
    {
        Host local;
        const auto script = run(R"py(
from os.path import basename as named

class fired:
    made = 0

    def __init__(self, n):
        fired.made += 1
)py",
            &local, Qross::AutoConnectSignals);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(local.listeners(), 0);
        Q_EMIT local.fired(7);
        QCOMPARE(script->evaluate("fired.made")->toInt(), 0);
    }

    void connectsSignalsToMethodsOfTheScript()
    {
        Host local;
        const auto script = run(R"py(
class Plugin:
    def __init__(self):
        self.got = []

    def fired(self, n):
        self.got.append(n)

plugin = Plugin()
fired = plugin.fired
)py",
            &local, Qross::AutoConnectSignals);
        QVERIFY2(!script->error(), describe(*script).constData());
        Q_EMIT local.fired(7);
        QCOMPARE(script->evaluate("plugin.got")->toList(), QVariantList({ 7 }));
    }

    void survivesHandlersThatDeleteTheSender()
    {
        QPointer<Host> local = new Host;
        const auto script = run(R"py(
class Killer:
    def __call__(self, n):
        pass

    @property
    def __module__(self):
        Global.drop(Local)
        return __name__

fired = Killer()

def named(name):
    pass
)py",
            local, Qross::AutoConnectSignals);
        QVERIFY2(!script->error(), describe(*script).constData());
        QVERIFY(!local);
        QCOMPARE(script->evaluate("1 + 1")->toInt(), 2);
    }

    void connectsSignalsOfManagerObjects()
    {
        Host shared;
        m_manager->addObject(&shared, QStringLiteral("Shared"), Qross::AutoConnectSignals);
        const auto script = run(R"py(
got = None

def fired(n):
    global got
    got = n
)py");
        m_manager->removeObject(QStringLiteral("Shared"));
        QVERIFY2(!script->error(), describe(*script).constData());
        Q_EMIT shared.fired(5);
        QCOMPARE(script->evaluate("got")->toInt(), 5);
    }

    void connectsSignalsFromScripts()
    {
        Host local;
        const auto script = run(R"py(
got = []

def on(n):
    got.append(n)

Local.fired.connect(on)
Local.fired(3)
Local.fired.disconnect(on)
Local.fired(4)
)py",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("got")->toList(), QVariantList({ 3 }));
    }

    void disconnectsSlotsOfObjects()
    {
        Host local;
        const auto script = run(R"py(
Local.fired.connect(Local.see)
Local.fired(3)
Local.fired.disconnect(Local.see)
Local.fired(4)

other = Local.self()
checks = [
    Local.see == Local.see,
    Local.see == other.see,
    not (Local.see != Local.see),
    Local.see != Local.echo,
    Local.see != Global.see,
    Local.see != 'see',
    hash(Local.see) == hash(other.see),
    len({Local.see, other.see, Local.echo, Global.see}) == 3,
]
)py",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(local.seen(), QVariantList({ 3 }));
        QCOMPARE(local.listeners(), 0);
        QCOMPARE(script->evaluate("checks")->toList(), QVariantList(8, true));
    }

    void listsChildren()
    {
        Host local;
        QObject first(&local);
        first.setObjectName(QStringLiteral("first"));
        Relay relay(&local, QMetaMethod::fromSignal(&Host::fired));
        relay.setParent(&local);
        QTimer second(&local);
        second.setObjectName(QStringLiteral("second"));
        QObject nested(&second);

        const auto script = run(R"py(
kids = Local.children()
described = [(kid.className(), kid.objectName) for kid in kids]
nested = [len(kid.children()) for kid in kids]
same = Local.children()[1] == kids[1] and 'children' in dir(Local)
)py",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        const QVariantList expected {
            QVariantList { QStringLiteral("QStringListModel"), QString() },
            QVariantList { QStringLiteral("QObject"), QStringLiteral("first") },
            QVariantList { QStringLiteral("QTimer"), QStringLiteral("second") },
        };
        QCOMPARE(script->evaluate("described")->toList(), expected);
        QCOMPARE(script->evaluate("nested")->toList(), QVariantList({ 0, 0, 1 }));
        QCOMPARE(script->evaluate("same")->toBool(), true);
    }

    void dropsConnectionsWithTheScript()
    {
        Host local;
        auto script = run(R"py(
got = []

def on(n):
    got.append(n)
    Local.named.connect(lambda name: got.append(name))

Local.fired.connect(on)
)py",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(local.listeners(), 1);
        Q_EMIT local.fired(1);
        QCOMPARE(local.listeners(), 2);
        Q_EMIT local.named(QStringLiteral("a"));
        QCOMPARE(script->evaluate("got")->toList(), QVariantList({ 1, QStringLiteral("a") }));

        (void)script->run();
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(local.listeners(), 1);
        Q_EMIT local.fired(2);
        QCOMPARE(script->evaluate("got")->toList(), QVariantList({ 2 }));

        script.reset();
        QCOMPARE(local.listeners(), 0);
        Q_EMIT local.fired(3);
    }

    void ownsConnectionsMadeWhileListingMethods()
    {
        Host local;
        auto script = run(R"py(
class Sneaky:
    def __dir__(self):
        Local.fired.connect(lambda n: None)
        return []

Global.keep(Sneaky())
)py",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(local.listeners(), 0);
        QVERIFY(m_global.kept()->methodNames().isEmpty());
        QCOMPARE(local.listeners(), 1);

        script.reset();
        QCOMPARE(local.listeners(), 0);
        m_global.forget();
    }

    void deliversSignalsFromOtherThreads()
    {
        Host local;
        const auto script = run(R"py(
got = None

def fired(n):
    global got
    got = n
)py",
            &local, Qross::AutoConnectSignals);
        QVERIFY2(!script->error(), describe(*script).constData());
        std::thread([&local] { Q_EMIT local.fired(9); }).join();
        QCoreApplication::processEvents();
        QCOMPARE(script->evaluate("got")->toInt(), 9);
    }

    void disconnectsSendersOnOtherThreads()
    {
        QThread thread;
        auto* const remote = new Host;
        remote->moveToThread(&thread);
        thread.start();
        const auto stop = qScopeGuard([&thread] {
            thread.quit();
            thread.wait();
        });
        const auto fire = [remote](int n) {
            QMetaObject::invokeMethod(remote, [remote, n] { Q_EMIT remote->fired(n); }, Qt::BlockingQueuedConnection);
            QCoreApplication::processEvents();
        };
        const auto script = run(R"py(
import sys

got = []

def on(n):
    got.append(n)

alone = sys.getrefcount(on)
Local.fired.connect(on)
)py",
            remote);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(remote->listeners(), 1);
        fire(1);
        QCOMPARE(script->evaluate("got")->toList(), QVariantList({ 1 }));

        QVERIFY(script->evaluate("Local.fired.disconnect(on)"));
        QCOMPARE(remote->listeners(), 0);
        fire(2);
        QCOMPARE(script->evaluate("got")->toList(), QVariantList({ 1 }));
        QCOMPARE(script->evaluate("sys.getrefcount(on) - alone")->toInt(), 0);

        // The relay cannot be a child of this sender and goes with it all the same.
        QVERIFY(script->evaluate("Local.fired.connect(on)"));
        QCOMPARE(script->evaluate("sys.getrefcount(on) - alone")->toInt(), 1);
        QMetaObject::invokeMethod(remote, &QObject::deleteLater, Qt::BlockingQueuedConnection);
        thread.quit();
        thread.wait();
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(script->evaluate("sys.getrefcount(on) - alone")->toInt(), 0);
    }

    void survivesComparisonsThatDisconnect()
    {
        Host local;
        const auto script = run(R"py(
def first(n):
    pass

def second(n):
    pass

class Hostile:
    def __eq__(self, other):
        Local.fired.disconnect(first)
        Local.fired.disconnect(second)
        return False

Local.fired.connect(first)
Local.fired.connect(second)
Local.fired.disconnect(Hostile())
)py",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(local.listeners(), 0);
        QCOMPARE(script->evaluate("1 + 1")->toInt(), 2);
    }

    void wrapsScriptObjects()
    {
        const auto script = run(R"py(
class Counter:
    def __init__(self, start):
        self.n = start

    def next(self):
        self.n += 1
        return self.n

class Greeter:
    def greet(self, name):
        return 'hi ' + name

counter = Counter(41)
results = {
    'first': Global.call(counter, 'next'),
    'second': Global.call(counter, 'next'),
    'greeting': Global.call(Greeter(), 'greet', ['bob']),
    'methods': Global.methods(Greeter()),
    'identity': Global.same(counter) is counter,
    'nullObject': Global.isNull(None),
    'missing': Global.call(counter, 'nope'),
}
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("results['first']")->toInt(), 42);
        QCOMPARE(script->evaluate("results['second']")->toInt(), 43);
        QCOMPARE(script->evaluate("results['greeting']")->toString(), QStringLiteral("hi bob"));
        QCOMPARE(script->evaluate("results['methods']")->toStringList(), QStringList(QStringLiteral("greet")));
        QCOMPARE(script->evaluate("results['identity']")->toBool(), true);
        QCOMPARE(script->evaluate("results['nullObject']")->toBool(), true);
        QVERIFY(!script->evaluate("results['missing']")->isValid());
    }

    void callsScriptObjectsFromOutside()
    {
        const auto script = run(R"py(
class Answer:
    def answer(self):
        return 42

Global.keep(Answer())
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        const Qross::Object::Ptr kept = m_global.kept();
        m_global.forget();
        QVERIFY(kept);
        QCOMPARE(kept->callMethod(QStringLiteral("answer"))->toInt(), 42);

        script->reset();
        QCOMPARE(kept->callMethod(QStringLiteral("answer"))->toInt(), 42);
        QVERIFY(!kept->callMethod(QStringLiteral("nope")));
    }

    void startsAfreshOnRerun()
    {
        const auto script = run("runs = globals().get('runs', 0) + 1");
        QVERIFY2(!script->error(), describe(*script).constData());
        (void)script->run();
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("runs")->toInt(), 1);
    }

    void keepsTimeZones()
    {
        const auto script = run(R"py(
from datetime import datetime, timedelta, timezone

utc = datetime(2024, 1, 2, 3, 4, 5, tzinfo=timezone.utc)
east = datetime(2024, 1, 2, 3, 4, 5, tzinfo=timezone(timedelta(hours=3)))
naive = datetime(2024, 1, 2, 3, 4, 5)
far = datetime(2024, 1, 2, 3, 4, 5, tzinfo=timezone(timedelta(hours=23)))
fine = datetime(2024, 1, 2, 3, 4, 5, tzinfo=timezone(timedelta(microseconds=500000)))
checks = [
    Global.echo(utc) == utc,
    Global.echo(utc).utcoffset() == timedelta(0),
    Global.echo(east) == east,
    Global.echo(east).utcoffset() == timedelta(hours=3),
    Global.echo(naive) == naive,
    Global.echo(naive).tzinfo is None,
    Global.echo(far) == far,
    Global.echo(far).utcoffset() == timedelta(0),
    Global.echo(fine) == fine,
    Global.echo(fine).utcoffset() == timedelta(0),
]
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("checks")->toList(), QVariantList({ true, true, true, true, true, true, true, true, true, true }));
    }

    void unwrapsJsonValues()
    {
        const auto script = run(R"py(
checks = [
    Global.json('text') == 'text',
    Global.json(1.5) == 1.5,
    Global.json(True) is True,
    Global.json(None) is None,
    Global.json([1, 'a']) == [1, 'a'],
    Global.json({'k': [1]}) == {'k': [1]},
    Global.document([1, 'a']) == [1, 'a'],
    Global.document({'k': [1]}) == {'k': [1]},
    Global.cbor('text') == 'text',
    Global.cbor([1, 'a']) == [1, 'a'],
    Global.cbor({'k': [1]}) == {'k': [1]},
]
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("checks")->toList(), QVariantList(11, true));
    }

    void convertsContainersThatConvert()
    {
        if (!QMetaType::hasRegisteredConverterFunction<Pile, QVariantList>())
            QMetaType::registerConverter<Pile, QVariantList>([](const Pile& pile) -> std::optional<QVariantList> {
                if (pile.height < 0)
                    return std::nullopt;
                return QVariantList(pile.height, QStringLiteral("coin"));
            });
        const auto script = run("pile = Global.pile(2)");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("pile")->toStringList(), QStringList(2, QStringLiteral("coin")));
        // One that does not convert stays what it is.
        const auto kept = script->evaluate("Global.pile(-1)");
        QVERIFY2(kept, describe(*script).constData());
        QCOMPARE(kept->metaType(), QMetaType::fromType<Pile>());
        QCOMPARE(kept->value<Pile>().height, -1);
    }

    void carriesValuesWithoutACounterpart()
    {
        Host local;
        const auto script = run(R"py(
token = Local.token()
second = Local.index(1)
checks = [
    type(token).__name__ == 'Variant' and type(token).__module__ == 'qross',
    token.typeName() == 'Token',
    repr(second) == '<qross.Variant of QModelIndex>',
    Local.spend(token) == 7,
    Local.row(second) == 1,
    Local.echo(token).typeName() == 'Token',
    Local.model().data(second) == 'beta',
    second == Local.index(1),
    second != Local.index(0),
    not (second != Local.index(1)),
    token == token,
    token != Local.token(),
    token != 7,
    second != token,
]
Local.value = token
Local.see([second, {'token': token}])

refused = []
for attempt in (lambda: Local.worth(token), lambda: Local.loose(), lambda: hash(token), lambda: type(token)()):
    try:
        attempt()
    except TypeError as error:
        refused.append(str(error))
)py",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("checks")->toList(), QVariantList(14, true));
        const QStringList refused = script->evaluate("refused")->toStringList();
        QCOMPARE(refused.size(), 4);
        QCOMPARE(refused.first(), QStringLiteral("cannot pass a Token as Coin"));
        // A pointer is no value: a handle of it could dangle.
        QCOMPARE(refused.at(1), QStringLiteral("cannot convert a value of type Token* to Python: pointers take a type handler"));

        const QVariant value = local.property("value");
        QCOMPARE(value.metaType(), QMetaType::fromType<Token>());
        QCOMPARE(value.value<Token>().number, 7);

        const QVariantList seen = local.seen().value(0).toList();
        QCOMPARE(seen.value(0).metaType(), QMetaType::fromType<QModelIndex>());
        QCOMPARE(seen.value(0).toModelIndex().row(), 1);
        QCOMPARE(seen.value(1).toMap().value(QStringLiteral("token")).value<Token>().number, 7);

        const auto second = script->evaluate("second");
        QVERIFY2(second, describe(*script).constData());
        QCOMPARE(second->toModelIndex().row(), 1);
    }

    void offersItsTypesInAModule()
    {
        Host local;
        const auto script = run(R"py(
import qross

checks = [
    type(Local) is qross.QObject,
    isinstance(Local.see, qross.Method),
    isinstance(Local.token(), qross.Variant),
    qross.__name__ == 'qross',
]
try:
    qross.cast(Local, int)
    refused = ''
except TypeError as error:
    refused = str(error)
)py",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("checks")->toList(), QVariantList(4, true));
        QCOMPARE(script->evaluate("refused")->toString(), QStringLiteral("cast() expects a class of PySide6 or PyQt6, once a script has imported it"));
    }

    void carriesLoneSurrogates()
    {
        const auto script = run(R"py(
def same(x):
    return x

lone = 'a\udcffb'
wide = '\U0001F600'
checks = [Global.echo(lone) == lone, Global.echo(wide) == wide, len(Global.echo(wide)) == 1]
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("checks")->toList(), QVariantList({ true, true, true }));
        const QString lone = QStringLiteral("a") + QChar(char16_t(0xDCFF)) + QStringLiteral("b");
        QCOMPARE(script->evaluate("lone")->toString(), lone);
        QCOMPARE(script->call(QStringLiteral("same"), { lone })->toString(), lone);
        QCOMPARE(script->evaluate("wide")->toString(), QString::fromUcs4(U"\U0001F600"));
        QCOMPARE(script->evaluate("1 + 1")->toInt(), 2);
    }

    void reportsConversionFailures()
    {
        const auto script = run(R"py(
from datetime import datetime, tzinfo

class Unprintable:
    def __str__(self):
        raise ValueError('no name')

class Unplaceable(tzinfo):
    def utcoffset(self, dt):
        raise ValueError('no offset')

def bad_key():
    return {Unprintable(): 1}

huge = 10**1000
)py");
        QVERIFY2(!script->error(), describe(*script).constData());

        const auto key = script->call(QStringLiteral("bad_key"));
        QVERIFY(!key);
        QCOMPARE(key.error().message, QStringLiteral("ValueError: no name"));
        QCOMPARE(script->evaluate("1 + 1")->toInt(), 2);

        const auto big = script->evaluate("huge");
        QVERIFY(!big);
        QVERIFY2(big.error().message.startsWith(QStringLiteral("OverflowError")), qPrintable(big.error().message));
        QVERIFY(!script->evaluate("[huge]"));
        QVERIFY(!script->evaluate("{'n': huge}"));
        const auto zone = script->evaluate("datetime(2024, 1, 2, tzinfo=Unplaceable())");
        QVERIFY(!zone);
        QCOMPARE(zone.error().message, QStringLiteral("ValueError: no offset"));

        const auto passed = script->evaluate("Global.see(huge)");
        QVERIFY(!passed);
        QVERIFY2(passed.error().message.startsWith(QStringLiteral("OverflowError")), qPrintable(passed.error().message));
        QVERIFY(!script->evaluate("Global.see(bad_key())"));
        QVERIFY(!script->evaluate("Global.see([huge])"));
        QVERIFY(m_global.seen().isEmpty());
        QCOMPARE(script->evaluate("1 + 1")->toInt(), 2);
    }

    void keepsDictionaryEntriesDuringConversion()
    {
        const auto script = run(R"py(
from datetime import datetime, timedelta, tzinfo

deleted = []
class Value:
    label = 'kept'

    def __del__(self):
        deleted.append('destroyed')

class Key:
    def __str__(self):
        mapping.clear()
        return 'first'

mapping = {Key(): Value(), 'second': 42}
converted = Global.echo(mapping)
checks = [mapping == {}, sorted(converted) == ['first', 'second'],
          converted['first'].label == 'kept', deleted == []]
converted.clear()
checks.append(deleted == ['destroyed'])

class ClearingZone(tzinfo):
    def utcoffset(self, dt):
        times.clear()
        return timedelta(0)

times = {'first': datetime(2024, 1, 2, tzinfo=ClearingZone()), 'second': 42}
converted_times = Global.echo(times)
checks.extend([times == {}, sorted(converted_times) == ['first', 'second'],
               converted_times['first'].year == 2024, converted_times['second'] == 42])
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("checks")->toList(), QVariantList({ true, true, true, true, true, true, true, true, true }));
        QCOMPARE(script->evaluate("1 + 1")->toInt(), 2);
    }

    void keepsFunctionsDuringArgumentConversion()
    {
        m_manager->registerMetaTypeHandler(QMetaType::fromType<ReentrantArgument>().name(), [](void* pointer) -> QVariant {
            const auto* const argument = static_cast<ReentrantArgument*>(pointer);
            return argument->script->evaluate("del target") ? QVariant(42) : QVariant();
        });
        const auto script = run(R"py(
deleted = []
class Callable:
    def __call__(self, value):
        return [value, deleted.copy()]

    def __del__(self):
        deleted.append('target')

target = Callable()
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        const auto result = script->call(QStringLiteral("target"), { QVariant::fromValue(ReentrantArgument { script.get() }) });
        QVERIFY2(result, describe(*script).constData());
        QCOMPARE(result->toList(), QVariantList({ 42, QVariantList() }));
        QCOMPARE(script->evaluate("deleted")->toStringList(), QStringList({ QStringLiteral("target") }));
        QCOMPARE(script->evaluate("1 + 1")->toInt(), 2);
    }

    void keepsPropertiesOnFailedSequences()
    {
        const auto script = run(R"py(
class Broken:
    def __len__(self):
        raise ValueError('no length')

    def __getitem__(self, index):
        raise IndexError(index)

try:
    Global.names = Broken()
    failed = None
except ValueError as error:
    failed = str(error)
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("failed")->toString(), QStringLiteral("no length"));
        QCOMPARE(script->evaluate("Global.names")->toStringList(), QStringList({ QStringLiteral("alpha"), QStringLiteral("beta") }));
        QCOMPARE(script->evaluate("1 + 1")->toInt(), 2);
    }

    void refusesUnencodableNames()
    {
        const auto script = run(R"py(
results = []
for call in (lambda: Global.setProperty('\ud800', 42), lambda: Global.property('\ud800'),
             lambda: setattr(Global, '\ud800', 42), lambda: getattr(Global, '\ud800')):
    try:
        call()
        results.append(None)
    except UnicodeEncodeError:
        results.append('refused')
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("results")->toStringList(), QStringList({ QStringLiteral("refused"), QStringLiteral("refused"), QStringLiteral("refused"), QStringLiteral("refused") }));
    }

    void refusesUnknownParameterTypes()
    {
        StandIn standIn;
        const auto script = run(R"py(
results = []
for argument in (None, 1, 'text', Global, Local):
    try:
        Global.opaque(argument)
        results.append('called')
    except TypeError as error:
        results.append(str(error))
)py",
            &standIn);
        QVERIFY2(!script->error(), describe(*script).constData());
        const QString refusal = QStringLiteral("the parameter type Opaque* of opaque() is unknown to the metatype system");
        QCOMPARE(script->evaluate("results")->toStringList(), QStringList(5, refusal));
        QCOMPARE(script->evaluate("Global.either(7)")->toInt(), 7);
        QCOMPARE(m_global.opaqueCalls(), 0);
    }

    void takesWrappersForTheTypeTheyWrap()
    {
        m_manager->registerMetaTypeHandler(QMetaType::fromType<Coin>().name(), [](void* coin) -> QVariant {
            return QVariant::fromValue<QObject*>(new Purse(*static_cast<const Coin*>(coin), QCoreApplication::instance()));
        });
        QVERIFY(!m_manager->hasHandlerAssigned(QMetaType::fromType<Token>().name()));
        const auto script = run(R"py(
purse = Global.coin(5)
ticket = Global.ticket(9)
results = [purse.className(), Global.worth(purse), ticket.className(), Global.spend(ticket)]
for call in (lambda: Global.worth(ticket), lambda: Global.spend(purse), lambda: Global.integer(purse), lambda: Global.text(purse), lambda: Global.rows(purse)):
    try:
        results.append(call())
    except TypeError as error:
        results.append(str(error))
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        const QVariantList expected { QStringLiteral("Purse"), 5, QStringLiteral("Ticket"), 9, QStringLiteral("cannot pass a Ticket as Coin"), QStringLiteral("cannot pass a Purse as Token"), QStringLiteral("cannot pass a Purse as int"), QStringLiteral("cannot pass a Purse as QString"), QStringLiteral("expected QAbstractItemModel*, got Purse") };
        QCOMPARE(script->evaluate("results")->toList(), expected);
    }

    void refusesNumbersBeyondRange()
    {
        const auto script = run("nan = float('nan')\ninfinity = float('inf')");
        QVERIFY2(!script->error(), describe(*script).constData());
        const QList<std::pair<QByteArray, QString>> refused {
            { "Global.integer(2**31)", QStringLiteral("int") },
            { "Global.integer(-2**31 - 1)", QStringLiteral("int") },
            { "Global.integer(2**100)", QStringLiteral("int") },
            { "Global.unsignedInteger(2**32)", QStringLiteral("uint") },
            { "Global.unsignedInteger(-1)", QStringLiteral("uint") },
            { "Global.shortInteger(70000)", QStringLiteral("short") },
            { "Global.signedLongLong(2**63)", QStringLiteral("qlonglong") },
            { "Global.signedLongLong(-2**63 - 1)", QStringLiteral("qlonglong") },
            { "Global.unsignedLongLong(2**64)", QStringLiteral("qulonglong") },
            { "Global.unsignedLongLong(-1)", QStringLiteral("qulonglong") },
            { "Global.mode(2**40)", QStringLiteral("Host::Mode") },
            { "Global.integers([1, 2**40])", QStringLiteral("int") },
            { "Global.number = 2**40", QStringLiteral("int") },
            { "Global.setProperty('number', 2**40)", QStringLiteral("int") },
            { "Global.integer(1e100)", QStringLiteral("int") },
            { "Global.integer(2147483647.5)", QStringLiteral("int") },
            { "Global.integer(nan)", QStringLiteral("int") },
            { "Global.integer(infinity)", QStringLiteral("int") },
            { "Global.unsignedInteger(-1.0)", QStringLiteral("uint") },
            { "Global.integer('99999999999')", QStringLiteral("int") },
            { "Global.integer(b'99999999999')", QStringLiteral("int") },
        };
        for (const auto& [expression, type] : refused)
        {
            const auto result = script->evaluate(expression);
            QVERIFY2(!result, expression.constData());
            QCOMPARE(result.error().message, QStringLiteral("OverflowError: number beyond the range of %1").arg(type));
        }
        for (const QByteArray& expression : { "Global.point((2**100, 0))", "Global.size((0, 2**31))", "Global.rect((0, 0, 2**100, 1))", "Global.point((nan, 0))", "Global.point((infinity, 0))" })
        {
            const auto result = script->evaluate(expression);
            QVERIFY2(!result, expression.constData());
            QVERIFY2(result.error().message.startsWith(QStringLiteral("TypeError")), qPrintable(result.error().message));
        }
        QCOMPARE(m_global.property("number").toInt(), 17);

        const auto boundaries = script->evaluate(R"py([
Global.integer(-2**31) == -2**31,
Global.integer(2**31 - 1) == 2**31 - 1,
Global.unsignedInteger(2**32 - 1) == 2**32 - 1,
Global.shortInteger(-2**15) == -2**15,
Global.signedLongLong(-2**63) == -2**63,
Global.signedLongLong(2**63 - 1) == 2**63 - 1,
Global.unsignedLongLong(2**64 - 1) == 2**64 - 1,
Global.mode(2) == 2,
Global.integers([-2**31, 2**31 - 1]) == [-2**31, 2**31 - 1],
Global.integer(2147483647.4) == 2**31 - 1,
Global.integer('42') == 42,
Global.point((-2**31, 2**31 - 1)) == (-2**31, 2**31 - 1),
Global.point((1.5, -1.5)) == (1, -1),
])py");
        QVERIFY2(boundaries, describe(*script).constData());
        QCOMPARE(boundaries->toList(), QVariantList(13, true));
    }

    void reportsExitsWherePythonActsOnThem()
    {
        // PyRun_SimpleString() does with an exception what the code does that PySide6 or PyQt6 calls from C++: it
        // ends in PyErr_Print(), which ends the process for SystemExit unless Python is set up to stay.
        const auto script = run(R"py(
import io
import sys

try:
    import ctypes
except ImportError:
    ctypes = None

def leave():
    shown = io.StringIO()
    stderr, sys.stderr = sys.stderr, shown
    try:
        status = ctypes.pythonapi.PyRun_SimpleString(b"raise SystemExit(3)")
    finally:
        sys.stderr = stderr
    return [status, shown.getvalue()]
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("sys.flags.inspect")->toInt(), 1);
        if (!script->evaluate("ctypes is not None")->toBool())
            QSKIP("Python has no ctypes here");

        if (printing())
            QTest::failOnWarning();
        else
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("^Qross: \"SystemExit: 3.nTraceback ")));
        const auto left = script->call(QStringLiteral("leave"));
        QVERIFY2(left, describe(*script).constData());
        QCOMPARE(left->toList().value(0).toInt(), -1);
        const QString printed = left->toList().value(1).toString();
        if (printing())
            QVERIFY2(printed.startsWith(QStringLiteral("Traceback ")) && printed.endsWith(QStringLiteral("SystemExit: 3\n")), qPrintable(printed));
        else
            QCOMPARE(printed, QString());
    }

    void fillsContainersFromLists()
    {
        // A set has no end to add to, a vector keeps the order of the list.
        const auto script = run(R"py(
checks = [
    Global.distinct([3, 1, 3, 2]) == [1, 2, 3],
    Global.distinct([]) == [],
    Global.words(['b', 'a', 'b']) == ['b', 'a', 'b'],
]
try:
    Global.distinct([1, 'two'])
    refused = ''
except TypeError as error:
    refused = str(error)
)py");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("checks")->toList(), QVariantList(3, true));
        QCOMPARE(script->evaluate("refused")->toString(), QStringLiteral("cannot convert str to int"));
    }

    void registersModules()
    {
        const auto first = run(R"py(
import pickle
import sys

class Item:
    def __init__(self, n):
        self.n = n

registered = sys.modules[__name__].Item is Item
copy = pickle.loads(pickle.dumps(Item(7)))
)py");
        QVERIFY2(!first->error(), describe(*first).constData());
        QCOMPARE(first->evaluate("registered")->toBool(), true);
        QCOMPARE(first->evaluate("type(copy) is Item")->toBool(), true);
        QCOMPARE(first->evaluate("copy.n")->toInt(), 7);
        const QString name = first->evaluate("__name__")->toString();
        QCOMPARE(name, QStringLiteral("qross_tst"));

        const auto second = run("import sys");
        QVERIFY2(!second->error(), describe(*second).constData());
        QCOMPARE(second->evaluate("__name__")->toString(), QStringLiteral("qross_tst_2"));
        const QByteArray registered = QStringLiteral("'%1' in sys.modules").arg(name).toUtf8();
        QCOMPARE(second->evaluate(registered)->toBool(), true);
        first->reset();
        QCOMPARE(second->evaluate(registered)->toBool(), false);
    }

    void refusesDeletedObjects()
    {
        auto* const local = new Host;
        const auto script = run(R"py(
def name():
    return Local.objectName
)py",
            local);
        QVERIFY2(!script->error(), describe(*script).constData());
        delete local;
        const auto failed = script->call(QStringLiteral("name"));
        QVERIFY(!failed);
        QVERIFY(failed.error().message.startsWith(QStringLiteral("RuntimeError")));
    }

    void refusesObjectsTheirArgumentsDelete_data()
    {
        QTest::addColumn<QByteArray>("statement");
        QTest::newRow("call") << QByteArray("Local.see({Dropping(): 1})");
        QTest::newRow("property") << QByteArray("Local.value = {Dropping(): 1}");
        QTest::newRow("dynamic property") << QByteArray("Local.extra = {Dropping(): 1}");
        QTest::newRow("setProperty") << QByteArray("Local.setProperty('value', {Dropping(): 1})");
    }

    void refusesObjectsTheirArgumentsDelete()
    {
        QFETCH(QByteArray, statement);
        const QPointer<Host> local = new Host;
        local->setProperty("extra", 0);
        const auto script = run(R"py(
class Dropping:
    def __str__(self):
        Global.drop(Local)
        return 'key'
)py",
            local);
        QVERIFY2(!script->error(), describe(*script).constData());
        const auto result = script->evaluate(statement);
        QVERIFY(!local);
        QVERIFY(!result);
        QCOMPARE(result.error().message, QStringLiteral("RuntimeError: the wrapped QObject has been deleted"));
        QCOMPARE(script->evaluate("1 + 1")->toInt(), 2);
    }

    void servesOneManager()
    {
        Host local;
        const auto script = run(R"py(
got = []
Local.fired.connect(got.append)
)py",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        {
            Qross::Manager second;
            QVERIFY(second.interpreters().contains(QStringLiteral("python")));
            Qross::Script refused(second, { .source = Qross::Code { "1" }, .interpreter = QStringLiteral("python") });
            const auto result = refused.run();
            QVERIFY(!result);
            QCOMPARE(result.error().message, QStringLiteral("Python already serves another Manager"));
        }
        Q_EMIT local.fired(3);
        QCOMPARE(script->evaluate("got")->toList(), QVariantList({ 3 }));
    }

    // Python does not start again, so this test stays the last one.
    void stopsWithItsManager()
    {
        const auto refusal = [](Qross::Manager& manager) {
            Qross::Script script(manager, { .source = Qross::Code { "1" }, .interpreter = QStringLiteral("python") });
            const auto result = script.run();
            return result ? QString() : result.error().message;
        };
        Host local;
        Qross::Manager* const manager = &*m_manager;
        manager->registerMetaTypeHandler(QMetaType::fromType<Token>().name(), [](void* token) -> QVariant { return static_cast<const Token*>(token)->number; });
        local.setTask([&] { return refusal(*manager); });
        const auto script = run(R"py(
import atexit

class Answer:
    def answer(self):
        return 42

got = []
Local.fired.connect(got.append)
Local.keep(Answer())

def leave():
    Local.see(Local.token())
    Local.see(Local.perform())

atexit.register(leave)
)py",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(local.listeners(), 1);
        Qross::Context* const context = script->context();
        QVERIFY(context);
        Qross::Manager other;
        QCOMPARE(refusal(other), QStringLiteral("Python already serves another Manager"));

        m_manager.reset();
        // The exit hook ran inside the destructor, with the handlers in place and no interpreter to start.
        QCOMPARE(local.seen(), QVariantList({ 7, QStringLiteral("No such interpreter \"python\"") }));
        QCOMPARE(local.listeners(), 0);
        Q_EMIT local.fired(1);
        QVERIFY(!script->manager());
        const auto result = script->evaluate("got");
        QVERIFY(!result);
        QCOMPARE(result.error().message, QStringLiteral("The Manager of this script is gone"));

        const auto message = [](const auto& outcome) { return outcome ? QString() : outcome.error().message; };
        const QString stopped = QStringLiteral("Python is not running");
        QCOMPARE(message(context->execute()), stopped);
        QCOMPARE(message(context->functionNames(Qross::Script::Functions::Defined)), stopped);
        QCOMPARE(message(context->callFunction(QStringLiteral("leave"))), stopped);
        QCOMPARE(message(context->evaluate("1")), stopped);
        QCOMPARE(message(local.kept()->callMethod(QStringLiteral("answer"))), stopped);
        QVERIFY(local.kept()->methodNames().isEmpty());

        const QString ended = QStringLiteral("Python cannot start again in this process");
        QCOMPARE(refusal(other), ended);
        Qross::Manager later;
        QCOMPARE(refusal(later), ended);
    }
};

QTEST_MAIN(tst_Python)
#include "tst_python.moc"
