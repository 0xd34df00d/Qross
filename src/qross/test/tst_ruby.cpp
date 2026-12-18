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
#include <csignal>
#include <expected>
#include <functional>
#include <algorithm>
#include <optional>
#include <thread>
#include <vector>
#include <QtCore/QCborValue>
#include <QtCore/QCoreApplication>
#include <QtCore/QDate>
#include <QtCore/QFile>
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
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtTest/QTest>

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

/// Wrapped by one test only, so that this test sees its Ruby class made.
class Stranger : public QObject
{
    Q_OBJECT
public Q_SLOTS:
    int answer() { return 42; }
};

class Host : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int number MEMBER m_number)
    Q_PROPERTY(QVariant value MEMBER m_value)

    Qross::Object::Ptr m_kept;
    QVariantList m_seen;
    QVariant m_value;
    std::function<QVariant()> m_task;
    int m_number = 17;
    int m_opaqueCalls = 0;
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

class tst_Ruby : public QObject
{
    Q_OBJECT

    Host m_global;
    std::optional<Qross::Manager> m_manager { std::in_place };
    struct sigaction m_termination = {};
    struct sigaction m_crash = {};

    std::unique_ptr<Qross::Script> run(const QByteArray& code, QObject* local = nullptr, Qross::ObjectOptions options = {})
    {
        Qross::Config config { .source = Qross::Code { code, QStringLiteral("tst") }, .interpreter = QStringLiteral("ruby") };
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
        sigaction(SIGTERM, nullptr, &m_termination);
        sigaction(SIGSEGV, nullptr, &m_crash);
    }

    void loads()
    {
        QVERIFY(m_manager->interpreters().contains(QStringLiteral("ruby")));
        QCOMPARE(m_manager->interpreterNameForFile(QStringLiteral("dir/test.rb")), QStringLiteral("ruby"));
        QVERIFY(m_manager->interpreter(QStringLiteral("ruby")));
    }

    void keepsSignalsWithTheApplication()
    {
        QVERIFY(m_manager->interpreter(QStringLiteral("ruby")));
        struct sigaction termination = {};
        sigaction(SIGTERM, nullptr, &termination);
        QCOMPARE(reinterpret_cast<void*>(termination.sa_handler), reinterpret_cast<void*>(m_termination.sa_handler));
    }

    void leavesCrashSignalsToRubyByDefault()
    {
        QVERIFY(m_manager->settings().ruby.crashHandlers);
        const auto script = run("nil");
        QVERIFY2(!script->error(), describe(*script).constData());
        struct sigaction crash = {};
        sigaction(SIGSEGV, nullptr, &crash);
        QVERIFY(reinterpret_cast<void*>(crash.sa_handler) != reinterpret_cast<void*>(m_crash.sa_handler));

        // With its handler, Ruby survives code of its own that uses up the stack of the machine.
        const auto result = script->evaluate(R"rb(
nested = []
200_000.times { nested = [nested] }
begin
  nested.inspect.size
rescue SystemStackError => error
  error.class.name
end
)rb");
        QVERIFY2(result, describe(*script).constData());
        QCOMPARE(result->toString(), QStringLiteral("SystemStackError"));
    }

    void reportsSyntaxErrors()
    {
        const auto script = run("ok = 1\nif (");
        QVERIFY(script->error());
        QVERIFY2(script->error()->message.startsWith(QStringLiteral("SyntaxError")), qPrintable(script->error()->message));
        QCOMPARE(script->error()->line, 2);
    }

    void reportsExceptions()
    {
        const auto script = run(R"rb(
def boom
  raise ArgumentError, 'boom'
end

boom
)rb");
        QVERIFY(script->error());
        QCOMPARE(script->error()->message, QStringLiteral("ArgumentError: boom"));
        QCOMPARE(script->error()->line, 3);
        QVERIFY2(script->error()->trace.contains(QStringLiteral("boom")), qPrintable(script->error()->trace));
        QVERIFY2(script->error()->trace.contains(QStringLiteral("tst:3")), qPrintable(script->error()->trace));
    }

    void listsFunctions()
    {
        const auto script = run(R"rb(
require 'set'

def first
end

second = lambda { 0 }

class Third
end

def fourth(x) = x

not_a_function = 1
)rb");
        QVERIFY2(!script->error(), describe(*script).constData());
        QStringList names = script->functionNames();
        names.sort();
        QCOMPARE(names, QStringList({ QStringLiteral("first"), QStringLiteral("fourth") }));
        QStringList callable = script->functionNames(Qross::Script::Functions::Callable);
        callable.sort();
        QCOMPARE(callable, names);
        QCOMPARE(script->evaluate("functionNames(self.Callable).sort")->toStringList(), names);
    }

    void callsFunctions()
    {
        const auto script = run(R"rb(
def add(a, b) = a + b

def same(x) = x

def nothing
end
)rb");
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

        // The invokables of self are not functions of the script.
        QVERIFY(!script->call(QStringLiteral("name")));
    }

    void reportsExceptionsFromCalls()
    {
        const auto script = run(R"rb(
def bad(x)
  raise TypeError, 'bad ' + x.to_s
end
)rb");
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
        QVERIFY(!script->evaluate("nil")->isValid());

        QCOMPARE(script->evaluate("extra = 5")->toInt(), 5);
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
        const auto script = run(R"rb(
checks = [
  name == 'tst',
  self.name == 'tst',
  Qross.interpreters.include?('ruby'),
  Global.objectName == 'Global',
  Local.objectName == 'Local',
  Local() == Local,
  Global.self == Global,
  Global.self != Local,
  Global.Fast == 1 && Local.Slow == 2 && Global.self.Slow == 2,
  Global.class::Fast == 1,
  Global.className == 'Host',
  Global.is_a?(::Qross::QObject),
  Global.class.name == 'Qross::Host',
  Global.respond_to?(:fired),
  Global.respond_to?(:objectName=),
  Global.inspect.include?('Global'),
  [Global, Global.self].uniq.size == 1,
]
ok = checks.all?
)rb",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QVERIFY2(script->evaluate("ok")->toBool(), qPrintable(script->evaluate("checks.inspect")->toString()));
    }

    void publishesObjectsNamedLikeItsTools()
    {
        Host local;
        local.setObjectName(QStringLiteral("Local"));
        const QByteArray code = R"rb(
@got = nil

def fired(n)
  @got = n
end

names = [binding.objectName, method.objectName, instance_eval.objectName]
)rb";
        Qross::Config config { .source = Qross::Code { code, QStringLiteral("tst") }, .interpreter = QStringLiteral("ruby") };
        for (const char* const name : { "binding", "method", "instance_eval" })
            config.objects << Qross::Published { &local, QString::fromLatin1(name), Qross::AutoConnectSignals };
        Qross::Script script(*m_manager, std::move(config));
        QVERIFY2(script.run(), describe(script).constData());
        QCOMPARE(script.evaluate("names")->toStringList(), QStringList(3, QStringLiteral("Local")));
        Q_EMIT local.fired(7);
        QCOMPARE(script.evaluate("@got")->toInt(), 7);
        QCOMPARE(script.functionNames(), QStringList(QStringLiteral("fired")));
        QCOMPARE(script.call(QStringLiteral("fired"), { 8 })->toInt(), 8);
    }

    void wrapsObjectsWithoutItsModule()
    {
        const auto vandal = run(R"rb(
saved = ::Qross
Object.send(:remove_const, :Qross)
::Qross = 1
)rb");
        QVERIFY2(!vandal->error(), describe(*vandal).constData());
        const auto restore = qScopeGuard([&vandal] { (void)vandal->evaluate("Object.send(:remove_const, :Qross)\n::Qross = saved"); });

        Stranger stranger;
        const auto script = run("answer = Local.answer", &stranger);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("answer")->toInt(), 42);
        QCOMPARE(script->evaluate("Local.class.name.nil?")->toBool(), true);
    }

    void takesNamesBeyondAscii()
    {
        Host local;
        const QByteArray code = R"rb(
def grüße(name) = "Grüße, #{name}"

answer = Object.new
def answer.maß = 42
Global.keep(answer)
)rb";
        Qross::Config config { .source = Qross::Code { code, QStringLiteral("tst") }, .interpreter = QStringLiteral("ruby") };
        config.objects << Qross::Published { &local, QStringLiteral("größe") } << Qross::Published { &local, QStringLiteral("Größe") };
        Qross::Script script(*m_manager, std::move(config));
        QVERIFY2(script.run(), describe(script).constData());
        const auto published = script.evaluate("[größe == Global, größe == Größe, Größe() == größe]");
        QVERIFY2(published, describe(script).constData());
        QCOMPARE(published->toList(), QVariantList({ false, true, true }));

        QCOMPARE(script.functionNames(), QStringList(QStringLiteral("grüße")));
        const auto greeting = script.call(QStringLiteral("grüße"), { QStringLiteral("Welt") });
        QVERIFY2(greeting, describe(script).constData());
        QCOMPARE(greeting->toString(), QStringLiteral("Grüße, Welt"));
        const auto missing = script.call(QStringLiteral("grüßt"));
        QVERIFY(!missing);
        QCOMPARE(missing.error().message, QStringLiteral("No such function \"grüßt\""));
        QVERIFY(!script.call(QString(QChar(0xd800))));

        const Qross::Object::Ptr kept = m_global.kept();
        m_global.forget();
        QVERIFY(kept);
        QCOMPARE(kept->callMethod(QStringLiteral("maß"))->toInt(), 42);
        QVERIFY(!kept->callMethod(QStringLiteral("maße")));
    }

    void connectsSignalsAutomatically()
    {
        Host local;
        const auto script = run(R"rb(
@got = nil

def fired(n)
  @got = n
end
)rb",
            &local, Qross::AutoConnectSignals);
        QVERIFY2(!script->error(), describe(*script).constData());
        Q_EMIT local.fired(7);
        Q_EMIT local.named(QStringLiteral("ignored"));
        QCOMPARE(script->evaluate("@got")->toInt(), 7);
    }

    void connectsSignalsOfManagerObjects()
    {
        Host shared;
        m_manager->addObject(&shared, QStringLiteral("Shared"), Qross::AutoConnectSignals);
        const auto script = run(R"rb(
@got = nil

def fired(n)
  @got = n
end
)rb");
        m_manager->removeObject(QStringLiteral("Shared"));
        QVERIFY2(!script->error(), describe(*script).constData());
        Q_EMIT shared.fired(5);
        QCOMPARE(script->evaluate("@got")->toInt(), 5);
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

        const auto script = run(R"rb(
kids = Local.children
@described = kids.map { |kid| [kid.className, kid.objectName] }
@nested = kids.map { |kid| kid.children.size }
@same = Local.children[1] == kids[1] && Local.respond_to?(:children)
)rb",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        const QVariantList expected {
            QVariantList { QStringLiteral("QStringListModel"), QString() },
            QVariantList { QStringLiteral("QObject"), QStringLiteral("first") },
            QVariantList { QStringLiteral("QTimer"), QStringLiteral("second") },
        };
        QCOMPARE(script->evaluate("@described")->toList(), expected);
        QCOMPARE(script->evaluate("@nested")->toList(), QVariantList({ 0, 0, 1 }));
        QCOMPARE(script->evaluate("@same")->toBool(), true);
    }

    void connectsSignalsFromScripts()
    {
        Host local;
        const auto script = run(R"rb(
@got = []

def on_fired(n)
  @got << n * 10
end

handler = Local.connect(:fired) { |n| @got << n }
Local.fired(3)
Local.disconnect(:fired, handler)
Local.fired(4)

Local.connect('fired(int)', method(:on_fired))
Local.fired(5)
Local.disconnect(:fired, method(:on_fired))
Local.fired(6)

Local.connect(:fired) { |n| @got << -n }
Local.disconnect(:fired)
Local.fired(7)
)rb",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("@got")->toList(), QVariantList({ 3, 50 }));

        const auto noHandler = script->evaluate("Local.connect(:named)");
        QVERIFY(!noHandler);
        QVERIFY(noHandler.error().message.startsWith(QStringLiteral("ArgumentError")));
        const auto noSignal = script->evaluate("Local.connect(:self) {}");
        QVERIFY(!noSignal);
        QVERIFY(noSignal.error().message.startsWith(QStringLiteral("ArgumentError")));
    }

    void survivesComparisonsThatDisconnect()
    {
        Host local;
        const auto script = run(R"rb(
class Hostile
  def call(n) = nil

  def ==(other)
    Local.disconnect(:fired)
    true
  end
end

Local.connect(:fired, Hostile.new)
Local.connect(:fired, Hostile.new)
Local.disconnect(:fired, Object.new)
)rb",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(local.listeners(), 0);
        QCOMPARE(script->evaluate("1 + 1")->toInt(), 2);
    }

    void dropsConnectionsWithTheScript()
    {
        Host local;
        auto script = run(R"rb(
@got = []

Local.connect(:fired) do |n|
  @got << n
  Local.connect(:named) { |name| @got << name }
end
)rb",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(local.listeners(), 1);
        Q_EMIT local.fired(1);
        QCOMPARE(local.listeners(), 2);
        Q_EMIT local.named(QStringLiteral("a"));
        QCOMPARE(script->evaluate("@got")->toList(), QVariantList({ 1, QStringLiteral("a") }));

        (void)script->run();
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(local.listeners(), 1);
        Q_EMIT local.fired(2);
        QCOMPARE(script->evaluate("@got")->toList(), QVariantList({ 2 }));

        script.reset();
        QCOMPARE(local.listeners(), 0);
        Q_EMIT local.fired(3);
    }

    void ownsConnectionsMadeWhileListingMethods()
    {
        Host local;
        auto script = run(R"rb(
class Sneaky
  def public_methods(all = true)
    Local.connect(:fired) { |n| }
    super
  end
end

Global.keep(Sneaky.new)
)rb",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(local.listeners(), 0);
        QVERIFY(m_global.kept()->methodNames().contains(QStringLiteral("public_methods")));
        QCOMPARE(local.listeners(), 1);

        script.reset();
        QCOMPARE(local.listeners(), 0);
        m_global.forget();
    }

    void deliversSignalsFromOtherThreads()
    {
        Host local;
        const auto script = run(R"rb(
@got = nil

def fired(n)
  @got = n
end
)rb",
            &local, Qross::AutoConnectSignals);
        QVERIFY2(!script->error(), describe(*script).constData());
        std::thread([&local] { Q_EMIT local.fired(9); }).join();
        QCoreApplication::processEvents();
        QCOMPARE(script->evaluate("@got")->toInt(), 9);
    }

    void refusesOtherThreads()
    {
        const auto script = run("def answer = 42");
        QVERIFY2(!script->error(), describe(*script).constData());
        std::expected<QVariant, Qross::Error> result;
        QStringList names;
        std::thread([&] {
            result = script->evaluate("answer");
            names = script->functionNames();
        }).join();
        QVERIFY(!result);
        QVERIFY2(result.error().message.contains(QStringLiteral("thread")), qPrintable(result.error().message));
        QVERIFY(names.isEmpty());
        QVERIFY(script->error());
        QVERIFY2(script->error()->message.contains(QStringLiteral("thread")), qPrintable(script->error()->message));
        QCOMPARE(script->evaluate("answer")->toInt(), 42);
        QCOMPARE(script->functionNames(), QStringList { QStringLiteral("answer") });
    }

    void startsNoScriptOnOtherThreads()
    {
        // Ruby belongs to the thread that asks for it first.
        QVERIFY(m_manager->interpreter(QStringLiteral("ruby")));
        Qross::Script script(*m_manager, { .source = Qross::Code { "def answer = 42" }, .interpreter = QStringLiteral("ruby") });
        std::expected<void, Qross::Error> result;
        std::thread([&] { result = script.run(); }).join();
        QVERIFY(!result);
        QVERIFY2(result.error().message.contains(QStringLiteral("thread")), qPrintable(result.error().message));
        // A context holds Ruby values, which only the Ruby thread may tell the collector of.
        QVERIFY(!script.context());

        QVERIFY2(script.run(), describe(script).constData());
        QCOMPARE(script.call(QStringLiteral("answer"))->toInt(), 42);
    }

    void keepsObjectsDroppedOnOtherThreads()
    {
        const auto script = run(R"rb(
require 'weakref'

kept = Object.new
@reference = WeakRef.new(kept)
Global.keep(kept)
kept = nil
)rb");
        QVERIFY2(!script->error(), describe(*script).constData());
        std::thread([this] { m_global.forget(); }).join();
        // Only the Ruby thread may take the object off the collector's list, and it has not been by yet.
        QCOMPARE(script->evaluate("GC.start; @reference.weakref_alive?")->toBool(), true);
        QVERIFY(script->evaluate("Global.keep(Object.new); GC.start"));
        m_global.forget();
        QCOMPARE(script->evaluate("1 + 1")->toInt(), 2);
    }

    void reportsConversionFailures()
    {
        const auto script = run(R"rb(
class Unprintable
  def to_s = raise('no name')
end

class Unplaceable < Time
  def utc? = raise('no zone')
end

class Unoffset < Time
  def utc_offset = raise('no offset')
end
)rb");
        QVERIFY2(!script->error(), describe(*script).constData());

        const auto key = script->evaluate("Global.echo({ Unprintable.new => 1 })");
        QVERIFY(!key);
        QVERIFY2(key.error().message.contains(QStringLiteral("no name")), qPrintable(key.error().message));
        QVERIFY(!script->evaluate("{ Unprintable.new => 1 }"));
        const auto zone = script->evaluate("Global.echo(Unplaceable.now)");
        QVERIFY(!zone);
        QVERIFY2(zone.error().message.contains(QStringLiteral("no zone")), qPrintable(zone.error().message));
        const auto offset = script->evaluate("Global.echo(Unoffset.now)");
        QVERIFY(!offset);
        QVERIFY2(offset.error().message.contains(QStringLiteral("no offset")), qPrintable(offset.error().message));
        QCOMPARE(script->evaluate("Global.echo({ 'k' => 1 })")->toMap().value(QStringLiteral("k")).toInt(), 1);
    }

    void refusesTimesBeyondRange()
    {
        const auto script = run(R"rb(
def huge = Time.at(2**100)

def far = Date.new(2**40, 1, 1)
)rb");
        QVERIFY2(!script->error(), describe(*script).constData());

        const auto huge = script->call(QStringLiteral("huge"));
        QVERIFY(!huge);
        QVERIFY2(huge.error().message.contains(QStringLiteral("range")), qPrintable(huge.error().message));
        const auto far = script->call(QStringLiteral("far"));
        QVERIFY(!far);
        QVERIFY2(far.error().message.startsWith(QStringLiteral("RangeError")), qPrintable(far.error().message));

        const auto passed = script->evaluate("Global.echo(Time.at(2**100))");
        QVERIFY(!passed);
        QVERIFY2(passed.error().message.contains(QStringLiteral("range")), qPrintable(passed.error().message));
        QVERIFY(!script->evaluate("[Time.at(2**100)]"));
        QVERIFY(!script->evaluate("{ 'time' => Time.at(2**100) }"));
        QCOMPARE(script->evaluate("Global.echo(Time.at(0).utc).year")->toInt(), 1970);
    }

    void refusesNumbersBeyondRange()
    {
        const auto script = run("nil");
        QVERIFY2(!script->error(), describe(*script).constData());
        const QList<std::pair<QByteArray, QString>> refused {
            { "Global.integer(2**31)", QStringLiteral("int") },
            { "Global.integer(-2**31 - 1)", QStringLiteral("int") },
            { "Global.integer(2**100)", QStringLiteral("int") },
            { "Global.unsignedInteger(2**32)", QStringLiteral("uint") },
            { "Global.unsignedInteger(-1)", QStringLiteral("uint") },
            { "Global.signedLongLong(2**63)", QStringLiteral("qlonglong") },
            { "Global.signedLongLong(-2**63 - 1)", QStringLiteral("qlonglong") },
            { "Global.unsignedLongLong(2**64)", QStringLiteral("qulonglong") },
            { "Global.unsignedLongLong(-1)", QStringLiteral("qulonglong") },
            { "Global.mode(2**40)", QStringLiteral("Host::Mode") },
            { "Global.integers([1, 2**40])", QStringLiteral("int") },
            { "Global.number = 2**100", QStringLiteral("int") },
            { "Global.setProperty('number', 2**100)", QStringLiteral("int") },
            { "Global.integer(1e100)", QStringLiteral("int") },
            { "Global.integer(2147483647.5)", QStringLiteral("int") },
            { "Global.integer(Float::NAN)", QStringLiteral("int") },
            { "Global.integer(Float::INFINITY)", QStringLiteral("int") },
            { "Global.unsignedInteger(-1.0)", QStringLiteral("uint") },
            { "Global.integer('99999999999')", QStringLiteral("int") },
            { "Global.integer('99999999999'.b)", QStringLiteral("int") },
        };
        for (const auto& [expression, type] : refused)
        {
            const auto result = script->evaluate(expression);
            QVERIFY2(!result, expression.constData());
            QCOMPARE(result.error().message, QStringLiteral("RangeError: number beyond the range of %1").arg(type));
        }
        for (const QByteArray& expression : { "Global.point([2**100, 0])", "Global.size([0, 2**31])", "Global.rect([0, 0, 2**100, 1])", "Global.point([Float::NAN, 0])", "Global.point([Float::INFINITY, 0])" })
        {
            const auto result = script->evaluate(expression);
            QVERIFY2(!result, expression.constData());
            QVERIFY2(result.error().message.startsWith(QStringLiteral("TypeError")), qPrintable(result.error().message));
        }
        QCOMPARE(m_global.property("number").toInt(), 17);
        const auto boundaries = script->evaluate(R"rb([
Global.integer(-2**31) == -2**31,
Global.integer(2**31 - 1) == 2**31 - 1,
Global.unsignedInteger(2**32 - 1) == 2**32 - 1,
Global.signedLongLong(-2**63) == -2**63,
Global.signedLongLong(2**63 - 1) == 2**63 - 1,
Global.unsignedLongLong(2**64 - 1) == 2**64 - 1,
Global.mode(2) == 2,
Global.integers([-2**31, 2**31 - 1]) == [-2**31, 2**31 - 1],
Global.integer(2147483647.4) == 2**31 - 1,
Global.integer('42') == 42,
Global.point([-2**31, 2**31 - 1]) == [-2**31, 2**31 - 1],
Global.point([1.5, -1.5]) == [1, -1],
])rb");
        QVERIFY2(boundaries, describe(*script).constData());
        QCOMPARE(boundaries->toList(), QVariantList(12, true));
    }

    void fillsContainersFromArrays()
    {
        // A set has no end to add to, a vector keeps the order of the array.
        const auto script = run(R"rb(
checks = [
  Global.distinct([3, 1, 3, 2]) == [1, 2, 3],
  Global.distinct([]) == [],
  Global.words(['b', 'a', 'b']) == ['b', 'a', 'b'],
]
refused = begin
  Global.distinct([1, 'two'])
  ''
rescue TypeError => error
  error.message
end
)rb");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("checks")->toList(), QVariantList(3, true));
        QCOMPARE(script->evaluate("refused")->toString(), QStringLiteral("cannot convert String to int"));
    }

    void refusesUnknownParameterTypes()
    {
        StandIn standIn;
        const auto script = run("nil", &standIn);
        QVERIFY2(!script->error(), describe(*script).constData());
        const auto results = script->evaluate(R"rb(
[nil, 1, 'text', Global, Local].map do |argument|
  Global.opaque(argument)
  'called'
rescue TypeError => error
  error.message
end
)rb");
        QVERIFY2(results, describe(*script).constData());
        const QString refusal = QStringLiteral("the parameter type Opaque* of opaque() is unknown to the metatype system");
        QCOMPARE(results->toStringList(), QStringList(5, refusal));
        QCOMPARE(script->evaluate("Global.either(7)")->toInt(), 7);
        QCOMPARE(m_global.opaqueCalls(), 0);
    }

    void takesWrappersForTheTypeTheyWrap()
    {
        m_manager->registerMetaTypeHandler(QMetaType::fromType<Coin>().name(), [](void* coin) -> QVariant {
            return QVariant::fromValue<QObject*>(new Purse(*static_cast<const Coin*>(coin), QCoreApplication::instance()));
        });
        QVERIFY(!m_manager->hasHandlerAssigned(QMetaType::fromType<Token>().name()));
        const auto script = run("nil");
        QVERIFY2(!script->error(), describe(*script).constData());
        const auto results = script->evaluate(R"rb(
purse = Global.coin(5)
ticket = Global.ticket(9)
calls = [[:worth, ticket], [:spend, purse], [:integer, purse], [:text, purse], [:rows, purse]]
[purse.className, Global.worth(purse), ticket.className, Global.spend(ticket)] + calls.map do |method, argument|
  Global.send(method, argument)
rescue TypeError => error
  error.message
end
)rb");
        QVERIFY2(results, describe(*script).constData());
        const QVariantList expected { QStringLiteral("Purse"), 5, QStringLiteral("Ticket"), 9, QStringLiteral("cannot pass a Ticket as Coin"), QStringLiteral("cannot pass a Purse as Token"), QStringLiteral("cannot pass a Purse as int"), QStringLiteral("cannot pass a Purse as QString"), QStringLiteral("expected QAbstractItemModel*, got Purse") };
        QCOMPARE(results->toList(), expected);
    }

    void reportsDateClassLookupFailures_data()
    {
        QTest::addColumn<QByteArray>("name");
        QTest::addColumn<bool>("autoload");
        QTest::newRow("Date value") << QByteArray("Date") << false;
        QTest::newRow("DateTime value") << QByteArray("DateTime") << false;
        QTest::newRow("Date autoload") << QByteArray("Date") << true;
        QTest::newRow("DateTime autoload") << QByteArray("DateTime") << true;
    }

    void reportsDateClassLookupFailures()
    {
        QFETCH(QByteArray, name);
        QFETCH(bool, autoload);
        const auto script = run(R"rb(
saved_date = ::Date
saved_datetime = ::DateTime
date = ::Date.new(2026, 1, 2)
def same(value) = value
nil
)rb");
        QVERIFY2(!script->error(), describe(*script).constData());
        const QByteArray restore = R"rb(
Object.send(:remove_const, :Date) if Object.const_defined?(:Date, false)
Object.send(:remove_const, :DateTime) if Object.const_defined?(:DateTime, false)
Object.const_set(:Date, saved_date)
Object.const_set(:DateTime, saved_datetime)
nil
)rb";
        const auto cleanup = qScopeGuard([&] { (void)script->evaluate(restore); });
        QByteArray code = "Object.send(:remove_const, :" + name + ")\n";
        code += autoload ? "Object.autoload(:" + name + ", '/qross/nonexistent/date')\n" : "Object.const_set(:" + name + ", 1)\n";
        code += name == "Date" ? "Object.new" : "date";

        const auto returned = script->evaluate(code);
        QVERIFY(!returned);
        const QString type = autoload ? QStringLiteral("LoadError:") : QStringLiteral("TypeError:");
        QVERIFY2(returned.error().message.startsWith(type), qPrintable(returned.error().message));
        const auto passed = script->call(QStringLiteral("same"), { QDate(2026, 1, 2) });
        QVERIFY(!passed);
        QVERIFY2(passed.error().message.startsWith(type), qPrintable(passed.error().message));

        QVERIFY(script->evaluate(restore));
        const auto recovered = script->call(QStringLiteral("same"), { QDate(2026, 1, 2) });
        QVERIFY2(recovered, describe(*script).constData());
        QCOMPARE(recovered->toDate(), QDate(2026, 1, 2));
    }

    void unwrapsJsonValues()
    {
        const auto script = run(R"rb(
checks = [
  Global.json('text') == 'text',
  Global.json(1.5) == 1.5,
  Global.json(true) == true,
  Global.json(nil).nil?,
  Global.json([1, 'a']) == [1, 'a'],
  Global.json({ 'k' => [1] }) == { 'k' => [1] },
  Global.document([1, 'a']) == [1, 'a'],
  Global.document({ 'k' => [1] }) == { 'k' => [1] },
  Global.cbor('text') == 'text',
  Global.cbor([1, 'a']) == [1, 'a'],
  Global.cbor({ 'k' => [1] }) == { 'k' => [1] },
]
)rb");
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
        const auto script = run(R"rb(
token = Local.token
@second = Local.index(1)
@checks = [
  token.class.name == 'Qross::Variant',
  token.typeName == 'Token',
  @second.inspect == '#<Qross::Variant of QModelIndex>',
  Local.spend(token) == 7,
  Local.row(@second) == 1,
  Local.echo(token).typeName == 'Token',
  Local.model.data(@second) == 'beta',
  @second == Local.index(1),
  @second != Local.index(0),
  !(@second != Local.index(1)),
  token == token,
  token != Local.token,
  token != 7,
  @second != token,
]
Local.value = token
Local.see([@second, { 'token' => token }])

@refused = []
[-> { Local.worth(token) }, -> { Local.loose }, -> { token.class.new }].each do |attempt|
  begin
    attempt.call
  rescue TypeError => error
    @refused << error.message
  end
end
)rb",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("@checks")->toList(), QVariantList(14, true));
        const QStringList refused = script->evaluate("@refused")->toStringList();
        QCOMPARE(refused.size(), 3);
        QCOMPARE(refused.first(), QStringLiteral("cannot pass a Token as Coin"));
        // A pointer is no value: a handle of it could dangle.
        QCOMPARE(refused.at(1), QStringLiteral("cannot convert a value of type Token* to Ruby: pointers take a type handler"));

        const QVariant value = local.property("value");
        QCOMPARE(value.metaType(), QMetaType::fromType<Token>());
        QCOMPARE(value.value<Token>().number, 7);

        const QVariantList seen = local.seen().value(0).toList();
        QCOMPARE(seen.value(0).metaType(), QMetaType::fromType<QModelIndex>());
        QCOMPARE(seen.value(0).toModelIndex().row(), 1);
        QCOMPARE(seen.value(1).toMap().value(QStringLiteral("token")).value<Token>().number, 7);

        const auto second = script->evaluate("@second");
        QVERIFY2(second, describe(*script).constData());
        QCOMPARE(second->toModelIndex().row(), 1);
    }

    void keepsTheDayOfDatesBeforeTheReform()
    {
        const auto script = run(R"rb(
def parts(date) = [date.year, date.month, date.day, date.jd]

def same(date) = date

def leap_day = Date.new(1500, 2, 29)
)rb");
        QVERIFY2(!script->error(), describe(*script).constData());
        for (const QDate& date : { QDate(2026, 1, 2), QDate(1582, 10, 15), QDate(1582, 10, 10), QDate(1500, 3, 1), QDate(1, 1, 1) })
        {
            const auto parts = script->call(QStringLiteral("parts"), { date });
            QVERIFY2(parts, describe(*script).constData());
            QCOMPARE(parts->toList(), QVariantList({ date.year(), date.month(), date.day(), date.toJulianDay() }));
            const auto same = script->call(QStringLiteral("same"), { date });
            QVERIFY2(same, describe(*script).constData());
            QCOMPARE(same->toDate(), date);
        }
        // Ruby counts the years before ours from zero, QDate from minus one.
        const QDate before(-1, 12, 31);
        const auto parts = script->call(QStringLiteral("parts"), { before });
        QVERIFY2(parts, describe(*script).constData());
        QCOMPARE(parts->toList(), QVariantList({ 0, 12, 31, before.toJulianDay() }));
        QCOMPARE(script->call(QStringLiteral("same"), { before })->toDate(), before);

        // A day the Julian calendar has and the Gregorian one, QDate's, has not.
        const auto leapDay = script->call(QStringLiteral("leap_day"));
        QVERIFY2(leapDay, describe(*script).constData());
        QCOMPARE(leapDay->toDate(), QDate(1500, 3, 10));
    }

    void keepsTimeZones()
    {
        const auto script = run(R"rb(
east = Time.new(2026, 1, 2, 12, 0, 0, '+03:00')
far = Time.new(2026, 1, 2, 12, 0, 0, '+23:00')
checks = [
  Global.echo(east) == east,
  Global.echo(east).utc_offset == 3 * 3600,
  Global.echo(far) == far,
  Global.echo(far).utc?,
]
)rb");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("checks")->toList(), QVariantList({ true, true, true, true }));
    }

    void wrapsScriptObjects()
    {
        const auto script = run(R"rb(
class Counter
  def initialize(start)
    @n = start
  end

  def next
    @n += 1
  end
end

class Greeter
  def greet(name) = 'hi ' + name
end

counter = Counter.new(41)
results = {
  'first' => Global.call(counter, 'next'),
  'second' => Global.call(counter, 'next'),
  'greeting' => Global.call(Greeter.new, 'greet', ['bob']),
  'methods' => Global.methods(Greeter.new),
  'identity' => Global.same(counter).equal?(counter),
  'nullObject' => Global.isNull(nil),
  'missing' => Global.call(counter, 'nope'),
}
)rb");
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
        const auto script = run(R"rb(
class Answer
  def answer = 42
end

Global.keep(Answer.new)
)rb");
        QVERIFY2(!script->error(), describe(*script).constData());
        const Qross::Object::Ptr kept = m_global.kept();
        m_global.forget();
        QVERIFY(kept);
        QCOMPARE(kept->callMethod(QStringLiteral("answer"))->toInt(), 42);

        script->reset();
        QCOMPARE(kept->callMethod(QStringLiteral("answer"))->toInt(), 42);
        QVERIFY(!kept->callMethod(QStringLiteral("nope")));
    }

    void survivesGarbageCollection()
    {
        Host local;
        const auto script = run(R"rb(
class Kept
  def answer = 42
end

@got = []
Local.connect(:fired) { |n| @got << n }
Global.keep(Kept.new)
wrapper = Local.self
GC.start
GC.compact
1000.times { Object.new }
GC.start
Local.fired(1)
)rb",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("@got")->toList(), QVariantList({ 1 }));
        QCOMPARE(script->evaluate("wrapper.objectName")->toString(), QString());
        QCOMPARE(script->evaluate("wrapper == Local")->toBool(), true);
        const Qross::Object::Ptr kept = m_global.kept();
        m_global.forget();
        QCOMPARE(kept->callMethod(QStringLiteral("answer"))->toInt(), 42);
    }

    void startsAfreshOnRerun()
    {
        const auto script = run("@runs = (@runs || 0) + 1");
        QVERIFY2(!script->error(), describe(*script).constData());
        (void)script->run();
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("@runs")->toInt(), 1);
    }

    void refusesDeletedObjects()
    {
        auto* const local = new Host;
        const auto script = run(R"rb(
def name_of = Local.objectName
)rb",
            local);
        QVERIFY2(!script->error(), describe(*script).constData());
        delete local;
        const auto failed = script->call(QStringLiteral("name_of"));
        QVERIFY(!failed);
        QVERIFY(failed.error().message.startsWith(QStringLiteral("RuntimeError")));
    }

    void refusesJumpsThroughTheApplication()
    {
        Host local;
        local.setTask([this] {
            const auto result = m_global.kept()->callMethod(QStringLiteral("run"));
            return result ? QStringLiteral("returned") : result.error().message;
        });
        for (const char* const jump : { "throw", "break", "return" })
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("LocalJumpError: %1 cannot pass through the application").arg(QLatin1String(jump))));
        const auto script = run(R"rb(
class Thrower
  def run = throw(:done, 'thrown')
  def to_s = throw(:done, 'thrown')
end

def emit(&handler)
  Local.connect(:named, handler)
  Local.named('a')
  'finished'
ensure
  Local.disconnect(:named)
end

def emit_returning
  emit(&proc { return 'returned' })
end

Global.keep(Thrower.new)
Local.connect(:fired) { |n| throw :done, 'thrown' }
@results = [
  catch(:done) { Local.fired(1); 'finished' },
  catch(:done) { Local.perform },
  catch(:done) do
    Global.echo({ Thrower.new => 1 })
  rescue LocalJumpError => error
    error.message
  end,
  emit { break 'broke' },
  emit_returning,
]
)rb",
            &local);
        m_global.forget();
        QVERIFY2(!script->error(), describe(*script).constData());
        const QString refusal = QStringLiteral("throw cannot pass through the application");
        const QStringList expected { QStringLiteral("finished"), QStringLiteral("LocalJumpError: ") + refusal, refusal, QStringLiteral("finished"), QStringLiteral("finished") };
        QCOMPARE(script->evaluate("@results")->toStringList(), expected);
        QCOMPARE(script->evaluate("1 + 1")->toInt(), 2);
    }

    void endsRecursionThroughTheApplication()
    {
#ifndef Q_OS_LINUX
        QSKIP("The backend knows the bounds of the stack only where pthread_getattr_np() tells them");
#endif
        Host local;
        const auto script = run(R"rb(
def fired(n)
  Local.fired(n + 1)
rescue SystemStackError => error
  $stopped ||= [n, error.message]
end

class Ball
  attr_reader :stopped

  def bounce(n)
    Global.call(self, 'bounce', [n + 1])
  rescue SystemStackError => error
    @stopped ||= [n, error.message]
  end
end
)rb",
            &local, Qross::AutoConnectSignals);
        QVERIFY2(!script->error(), describe(*script).constData());

        Q_EMIT local.fired(0);
        const QVariantList stopped = script->evaluate("$stopped")->toList();
        QCOMPARE(stopped.value(1).toString(), QStringLiteral("stack level too deep"));
        QCOMPARE_GT(stopped.value(0).toInt(), 100);

        const QVariantList bounced = script->evaluate("ball = Ball.new\nball.bounce(0)\nball.stopped")->toList();
        QCOMPARE(bounced.value(1).toString(), QStringLiteral("stack level too deep"));
        QCOMPARE_GT(bounced.value(0).toInt(), 100);

        // A fiber runs on a stack of its own, a small one.
        const QVariantList inFiber = script->evaluate("ball = Ball.new\nFiber.new { ball.bounce(0) }.resume\nball.stopped")->toList();
        QCOMPARE(inFiber.value(1).toString(), QStringLiteral("stack level too deep"));
        QCOMPARE_GT(inFiber.value(0).toInt(), 10);
        QCOMPARE_LT(inFiber.value(0).toInt(), bounced.value(0).toInt());

        const QVariantList inEnumerator = script->evaluate("$stopped = nil\nEnumerator.new { |yielder| Local.fired(0); yielder << $stopped }.next")->toList();
        QCOMPARE(inEnumerator.value(1).toString(), QStringLiteral("stack level too deep"));
        QCOMPARE_GT(inEnumerator.value(0).toInt(), 10);
        QCOMPARE(script->evaluate("1 + 1")->toInt(), 2);
    }

    void reportsRecursionNoScriptRescues()
    {
#ifndef Q_OS_LINUX
        QSKIP("The backend knows the bounds of the stack only where pthread_getattr_np() tells them");
#endif
        Host local;
        const auto script = run(R"rb(
def fired(n)
  $deepest = n
  Local.fired(n + 1)
  $returned = n
end
)rb",
            &local, Qross::AutoConnectSignals);
        QVERIFY2(!script->error(), describe(*script).constData());

        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("SystemStackError: stack level too deep")));
        Q_EMIT local.fired(0);
        QCOMPARE_GT(script->evaluate("$deepest")->toInt(), 100);
        QCOMPARE(script->evaluate("$returned")->toInt(), 0);
    }

    void callsTheApplicationFromFibersAndThreads()
    {
        const auto script = run("nil");
        QVERIFY2(!script->error(), describe(*script).constData());
        const auto results = script->evaluate(R"rb(
enumerator = Enumerator.new { |yielder| yielder << Global.integer(2) }
[Fiber.new { Global.integer(1) }.resume, enumerator.next, Thread.new { Global.integer(3) }.value]
)rb");
        QVERIFY2(results, describe(*script).constData());
        QCOMPARE(results->toList(), QVariantList({ 1, 2, 3 }));
    }

    void refusesObjectsTheirArgumentsDelete_data()
    {
        QTest::addColumn<QByteArray>("statement");
        QTest::newRow("call") << QByteArray("Local.see({ Dropping.new => 1 })");
        QTest::newRow("property") << QByteArray("Local.value = { Dropping.new => 1 }");
        QTest::newRow("dynamic property") << QByteArray("Local.extra = { Dropping.new => 1 }");
        QTest::newRow("setProperty") << QByteArray("Local.setProperty('value', { Dropping.new => 1 })");
        QTest::newRow("connect") << QByteArray("Local.connect(:fired, Dropping.new)");
    }

    void refusesObjectsTheirArgumentsDelete()
    {
        QFETCH(QByteArray, statement);
        const QPointer<Host> local = new Host;
        local->setProperty("extra", 0);
        const auto script = run(R"rb(
class Dropping
  def to_s
    Global.drop(Local)
    'key'
  end

  def respond_to?(name, all = false)
    Global.drop(Local) if name == :call
    true
  end
end
)rb",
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
        const auto script = run(R"rb(
@got = []
Local.connect(:fired) { |n| @got << n }
)rb",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        {
            Qross::Manager second;
            QVERIFY(second.interpreters().contains(QStringLiteral("ruby")));
            Qross::Script refused(second, { .source = Qross::Code { "1" }, .interpreter = QStringLiteral("ruby") });
            const auto result = refused.run();
            QVERIFY(!result);
            QCOMPARE(result.error().message, QStringLiteral("Ruby already serves another Manager"));
        }
        Q_EMIT local.fired(3);
        QCOMPARE(script->evaluate("@got")->toList(), QVariantList({ 3 }));
    }

    void reportsAFrozenLoadPath()
    {
        QTemporaryDir first;
        QTemporaryDir second;
        QVERIFY(first.isValid() && second.isValid());
        const auto write = [](const QString& path) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write("def answer = 42\n") > 0;
        };
        const QString before = first.filePath(QStringLiteral("before.rb"));
        const QString after = second.filePath(QStringLiteral("after.rb"));
        QVERIFY(write(before) && write(after));

        Qross::Script script(*m_manager, { .source = Qross::File { before }, .interpreter = QStringLiteral("ruby") });
        QVERIFY2(script.run(), describe(script).constData());
        QCOMPARE(script.call(QStringLiteral("answer"))->toInt(), 42);

        // Freezing $LOAD_PATH is for good, so the tests after this one run no files.
        QVERIFY(!run("$LOAD_PATH.freeze")->error());
        Qross::Script frozen(*m_manager, { .source = Qross::File { after }, .interpreter = QStringLiteral("ruby") });
        const auto result = frozen.run();
        QVERIFY(!result);
        QVERIFY2(result.error().message.contains(QStringLiteral("frozen")), qPrintable(result.error().message));
        QVERIFY(frozen.error());
        QVERIFY(!frozen.evaluate("1"));
    }

    // Ruby does not start again, so this test stays the last one.
    void stopsWithItsManager()
    {
        const auto refusal = [](Qross::Manager& manager) {
            Qross::Script script(manager, { .source = Qross::Code { "1" }, .interpreter = QStringLiteral("ruby") });
            const auto result = script.run();
            return result ? QString() : result.error().message;
        };
        Host local;
        Qross::Manager* const manager = &*m_manager;
        manager->registerMetaTypeHandler(QMetaType::fromType<Token>().name(), [](void* token) -> QVariant { return static_cast<const Token*>(token)->number; });
        local.setTask([&] { return refusal(*manager); });
        const auto script = run(R"rb(
class Answer
  def answer = 42
end

Local.keep(Answer.new)
Local.connect(:fired) { |n| }
at_exit do
  Local.see(Local.token)
  Local.see(Local.perform)
end
)rb",
            &local);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(local.listeners(), 1);
        Qross::Context* const context = script->context();
        QVERIFY(context);
        Qross::Manager other;
        QCOMPARE(refusal(other), QStringLiteral("Ruby already serves another Manager"));

        m_manager.reset();
        // The exit hook ran inside the destructor, with the handlers in place and no interpreter to start.
        QCOMPARE(local.seen(), QVariantList({ 7, QStringLiteral("No such interpreter \"ruby\"") }));
        QCOMPARE(local.listeners(), 0);
        Q_EMIT local.fired(1);
        QVERIFY(!script->manager());
        const auto result = script->evaluate("1");
        QVERIFY(!result);
        QCOMPARE(result.error().message, QStringLiteral("The Manager of this script is gone"));

        const QString stopped = QStringLiteral("Ruby is not running");
        const auto evaluated = context->evaluate("1");
        QVERIFY(!evaluated);
        QCOMPARE(evaluated.error().message, stopped);
        const auto called = local.kept()->callMethod(QStringLiteral("answer"));
        QVERIFY(!called);
        QCOMPARE(called.error().message, stopped);
        QVERIFY(local.kept()->methodNames().isEmpty());

        const QString ended = QStringLiteral("Ruby cannot start again in this process");
        QCOMPARE(refusal(other), ended);
        Qross::Manager later;
        QCOMPARE(refusal(later), ended);
    }
};

QTEST_MAIN(tst_Ruby)
#include "tst_ruby.moc"
