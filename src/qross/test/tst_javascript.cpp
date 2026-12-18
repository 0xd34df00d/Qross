/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include <qross/core/context.h>
#include <qross/core/manager.h>
#include <qross/core/object.h>
#include <qross/core/script.h>
#include <QtCore/QAbstractItemModel>
#include <QtCore/QCoreApplication>
#include <QtCore/QPointer>
#include <QtCore/QScopeGuard>
#include <QtCore/QStringListModel>
#include <QtCore/QThread>
#include <QtQml/QJSEngine>
#include <QtTest/QTest>

/// A type the engine has no counterpart for.
struct Token
{
    int number;
};
Q_DECLARE_METATYPE(Token)

class Host : public QObject
{
    Q_OBJECT

    Qross::Object::Ptr m_kept;
    Qross::Script* m_script = nullptr;
    QStringList m_failures;
    QVariant m_seen;
    Token m_loose { 9 };
    QStringListModel m_model { QStringList({ QStringLiteral("alpha"), QStringLiteral("beta") }), this };
public:
    enum Mode
    {
        Fast = 1,
        Slow = 2
    };
    Q_ENUM(Mode)

    Qross::Object::Ptr kept() const { return m_kept; }
    void forget() { m_kept.reset(); }
    int listeners() const { return receivers(SIGNAL(fired(int))) + receivers(SIGNAL(named(QString))); }
    int printers() const { return receivers(SIGNAL(print(QString))); }
    QStringList takeFailures() { return std::exchange(m_failures, {}); }
    void setScript(Qross::Script* script) { m_script = script; }
    QVariant seen() const { return m_seen; }
Q_SIGNALS:
    void fired(int n);
    void named(const QString& name);
    /// Named like a function every engine has.
    void print(const QString& text);
public Q_SLOTS:
    QObject* self() { return this; }
    QAbstractItemModel* model() { return &m_model; }
    Token token() { return { 7 }; }
    int spend(Token token) { return token.number; }
    Token* loose() { return &m_loose; }
    int peek(Token* token) { return token ? token->number : -1; }
    void see(const QVariant& value) { m_seen = value; }
    void keep(Qross::Object::Ptr object) { m_kept = object; }
    bool isNull(Qross::Object::Ptr object) { return object.isNull(); }
    Qross::Object::Ptr same(Qross::Object::Ptr object) { return object; }
    QStringList methods(Qross::Object::Ptr object) { return object ? object->methodNames() : QStringList(); }
    QVariant call(Qross::Object::Ptr object, const QString& method, const QVariantList& args = QVariantList())
    {
        return object ? object->callMethod(method, args).value_or(QVariant()) : QVariant();
    }
    /// call() that keeps why it failed.
    QVariant relay(Qross::Object::Ptr object, const QString& method, const QVariantList& args = QVariantList())
    {
        const auto result = object ? object->callMethod(method, args) : std::unexpected(Qross::Error { QStringLiteral("no object arrived") });
        if (!result)
            m_failures << result.error().message;
        return result.value_or(QVariant());
    }
    /// relay() in an engine that has an exception on its way.
    QVariant throwAndRelay(Qross::Object::Ptr object, const QString& method)
    {
        throwIntoScript();
        return relay(object, method);
    }
    /// The same for a function of the script.
    QVariant throwAndCall(const QString& function)
    {
        throwIntoScript();
        const auto result = m_script->call(function);
        if (!result)
            m_failures << result.error().message;
        return result.value_or(QVariant());
    }
private:
    void throwIntoScript()
    {
        QObject* engine = nullptr;
        QMetaObject::invokeMethod(m_script->context(), "engine", Q_RETURN_ARG(QObject*, engine));
        qobject_cast<QJSEngine*>(engine)->throwError(QStringLiteral("on its way"));
    }
};

class tst_JavaScript : public QObject
{
    Q_OBJECT

    Host m_global;
    Qross::Manager m_manager;

    std::unique_ptr<Qross::Script> run(const QByteArray& code, QObject* local = nullptr, Qross::ObjectOptions options = {})
    {
        Qross::Config config { .source = Qross::Code { code, QStringLiteral("tst") }, .interpreter = QStringLiteral("javascript") };
        if (local)
            config.objects << Qross::Published { local, QStringLiteral("Local"), options };
        auto script = std::make_unique<Qross::Script>(m_manager, std::move(config));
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
        m_manager.addObject(&m_global);
    }

    void loads()
    {
        QVERIFY(m_manager.interpreters().contains(QStringLiteral("javascript")));
        QVERIFY(!m_manager.interpreters().contains(QStringLiteral("qtscript")));
        QCOMPARE(m_manager.interpreterNameForFile(QStringLiteral("dir/test.js")), QStringLiteral("javascript"));
        QCOMPARE(m_manager.interpreterNameForFile(QStringLiteral("test.es")), QStringLiteral("javascript"));
        QVERIFY(m_manager.interpreter(QStringLiteral("javascript")));
    }

    void importsQtQml()
    {
        // Runs before any other script: the import registers the value types
        // for the whole process.
        Host local;
        {
            Qross::Script plain(m_manager, { .source = Qross::Code { "var row = Local.model().index(1, 0).row;", QStringLiteral("plain") }, .interpreter = QStringLiteral("javascript"), .options = { .javascript = { .qml = false } }, .objects = { { &local, QStringLiteral("Local") } } });
            QVERIFY(plain.run());
            QVERIFY(!plain.evaluate("row")->isValid());
        }

        const auto script = run("var index = Local.model().index(1, 0);", &local);
        QVERIFY(!script->error());
        QCOMPARE(script->evaluate("index.row")->toInt(), 1);
        QCOMPARE(script->evaluate("index.data()")->toString(), QStringLiteral("beta"));
    }

    void carriesValuesWithoutACounterpart()
    {
        Host local;
        const auto script = run("var token = Local.token(); var spent = Local.spend(token); Local.see([token]);", &local);
        QVERIFY(!script->error());
        QCOMPARE(script->evaluate("spent")->toInt(), 7);
        const QVariant seen = local.seen().toList().value(0);
        QCOMPARE(seen.metaType(), QMetaType::fromType<Token>());
        QCOMPARE(seen.value<Token>().number, 7);
        const auto token = script->evaluate("token");
        QVERIFY(token);
        QCOMPARE(token->value<Token>().number, 7);

        // The engine holds a pointer the same way, which Python and Ruby refuse to: what it points to is for
        // the application to keep alive.
        QCOMPARE(script->evaluate("Local.peek(Local.loose())")->toInt(), 9);
    }

    void refusesWidgetsWithoutTheApplicationForThem()
    {
        // This program has no QApplication, and the backend may be built without widgets.
        Qross::Script script(m_manager, { .source = Qross::Code { "1" }, .interpreter = QStringLiteral("javascript"), .options = { .javascript = { .widgets = true } } });
        const auto result = script.run();
        QVERIFY(!result);
        QVERIFY2(result.error().message.contains(QStringLiteral("widgets")), qPrintable(result.error().message));
    }

    void acceptsTheOldName()
    {
        QVERIFY(m_manager.hasInterpreter(QStringLiteral("qtscript")));
        QCOMPARE(m_manager.interpreter(QStringLiteral("qtscript")), m_manager.interpreter(QStringLiteral("javascript")));

        Qross::Script old(m_manager, { .source = Qross::Code { "var answer = 42;", QStringLiteral("old") }, .interpreter = QStringLiteral("qtscript") });
        QVERIFY(old.run());
        QCOMPARE(old.evaluate("answer")->toInt(), 42);
    }

    void reportsSyntaxErrors()
    {
        const auto script = run("var ok = 1;\nfoo(");
        QVERIFY(script->error());
        QVERIFY(script->error()->message.startsWith(QStringLiteral("SyntaxError")));
        QCOMPARE(script->error()->line, 2);
    }

    void reportsThrownErrors()
    {
        const auto script = run(R"js(
            function boom() {
                throw new Error('boom');
            }
            boom();
        )js");
        QVERIFY(script->error());
        QCOMPARE(script->error()->message, QStringLiteral("Error: boom"));
        QCOMPARE(script->error()->line, 3);
        QVERIFY(script->error()->trace.contains(QStringLiteral("boom")));
    }

    void reportsThrownValues()
    {
        const auto script = run("throw 42;");
        QVERIFY(script->error());
        QCOMPARE(script->error()->message, QStringLiteral("42"));
        QVERIFY(!script->error()->trace.isEmpty());
    }

    void acceptsErrorValues()
    {
        const auto script = run("var error = new Error('normal data');\nerror;");
        QVERIFY2(!script->error(), describe(*script).constData());
        QVERIFY(script->evaluate("error"));
        QCOMPARE(script->evaluate("error.message")->toString(), QStringLiteral("normal data"));
        QVERIFY(!script->evaluate("throw error"));
    }

    void skipsTheShebang()
    {
        const auto script = run("#!/usr/bin/env qross\nvar line = 2;\nfoo(");
        QVERIFY(script->error());
        QCOMPARE(script->error()->line, 3);
    }

    void listsFunctions()
    {
        const auto script = run(R"js(
            function first() {}
            var second = function() {};
            var notAFunction = 1;
            let third = () => 0;
        )js");
        QVERIFY(!script->error());
        const QStringList defined { QStringLiteral("first"), QStringLiteral("second") };
        QCOMPARE(script->functionNames(), defined);
        QCOMPARE(script->functionNames(Qross::Script::Functions::Callable), defined);
        QCOMPARE(script->evaluate("self.functionNames(self.Callable)")->toStringList(), defined);
    }

    void listsFunctionsWithoutRunningGetters()
    {
        const auto script = run(R"js(
            function good() {}
            var reads = 0;
            Object.defineProperty(this, 'counted', { enumerable: true, get: function() { reads++; return function() {}; } });
            Object.defineProperty(this, 'throwing', { enumerable: true, get: function() { throw new Error('no'); } });
        )js");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->functionNames(), QStringList { QStringLiteral("good") });
        QVERIFY(!script->error());
        QCOMPARE(script->evaluate("reads")->toInt(), 0);
    }

    void keepsGlobalsWhileListingFunctions()
    {
        const auto script = run(R"js(
            function good() {}
            function name() { return 'n'; }
            function names() { return 'ns'; }
            function property() { return 'p'; }
        )js");
        QVERIFY2(!script->error(), describe(*script).constData());
        const QStringList expected { QStringLiteral("good"), QStringLiteral("name"), QStringLiteral("names"), QStringLiteral("property") };
        QCOMPARE(script->functionNames(), expected);
        QCOMPARE(script->functionNames(), expected);
        QCOMPARE(script->call(QStringLiteral("names"))->toString(), QStringLiteral("ns"));
    }

    void reportsInterruptedEnumeration()
    {
        const auto script = run("function good() {}");
        QObject* engine = nullptr;
        QVERIFY(QMetaObject::invokeMethod(script->context(), "engine", Q_RETURN_ARG(QObject*, engine)));
        auto* const jsEngine = qobject_cast<QJSEngine*>(engine);
        QVERIFY(jsEngine);

        jsEngine->setInterrupted(true);
        QVERIFY(script->functionNames().isEmpty());
        QVERIFY(script->error());
        jsEngine->setInterrupted(false);
        QCOMPARE(script->functionNames(), QStringList { QStringLiteral("good") });
        QVERIFY(!script->error());
    }

    void callsFunctions()
    {
        const auto script = run(R"js(
            function add(a, b) { return a + b; }
            function same(x) { return x; }
            function nothing() {}
        )js");
        QVERIFY(!script->error());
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

    void reportsInterruptedCalls()
    {
        const auto script = run(R"js(
            function spin() { for (var i = 0; i < 10000000; i++) {} return i; }
            Global.keep({ spin: spin });
        )js");
        QVERIFY2(!script->error(), describe(*script).constData());
        QObject* engine = nullptr;
        QVERIFY(QMetaObject::invokeMethod(script->context(), "engine", Q_RETURN_ARG(QObject*, engine)));
        auto* const jsEngine = qobject_cast<QJSEngine*>(engine);
        QVERIFY(jsEngine);

        jsEngine->setInterrupted(true);
        const auto call = script->call(QStringLiteral("spin"));
        QVERIFY(!call);
        QVERIFY2(call.error().message.contains(QStringLiteral("Interrupted")), qPrintable(call.error().message));
        QVERIFY(script->error());
        const auto method = m_global.kept()->callMethod(QStringLiteral("spin"));
        QVERIFY(!method);
        QVERIFY2(method.error().message.contains(QStringLiteral("Interrupted")), qPrintable(method.error().message));
        jsEngine->setInterrupted(false);
        QCOMPARE(script->call(QStringLiteral("spin"))->toInt(), 10000000);
        QVERIFY(!script->error());
        QCOMPARE(m_global.kept()->callMethod(QStringLiteral("spin"))->toInt(), 10000000);
        m_global.forget();
    }

    void reportsExceptionsFromCalls()
    {
        const auto script = run(R"js(
            function bad(x) {
                throw new TypeError('bad ' + x);
            }
            function plain() { throw 'plain'; }
        )js");
        const auto bad = script->call(QStringLiteral("bad"), { 1 });
        QVERIFY(!bad);
        QCOMPARE(bad.error().message, QStringLiteral("TypeError: bad 1"));
        QCOMPARE(bad.error().line, 3);

        const auto plain = script->call(QStringLiteral("plain"));
        QVERIFY(!plain);
        QCOMPARE(plain.error().message, QStringLiteral("plain"));
    }

    void evaluates()
    {
        const auto script = run("var base = 40;");
        QCOMPARE(script->evaluate("base + 2")->toInt(), 42);
        QVERIFY(!script->error());

        const QVariant null = script->evaluate("null").value_or(QVariant());
        QVERIFY(null.isValid());
        QVERIFY(null.isNull());
        QVERIFY(!script->evaluate("undefined")->isValid());

        const auto failed = script->evaluate("(");
        QVERIFY(!failed);
        QVERIFY(failed.error().message.startsWith(QStringLiteral("SyntaxError")));
    }

    void publishesObjects()
    {
        Host local;
        local.setObjectName(QStringLiteral("Local"));
        const auto script = run(R"js(
            var ok = self.name() === 'tst'
                && Qross.interpreters().indexOf('javascript') >= 0
                && Global.objectName === 'Global'
                && Local.objectName === 'Local'
                && Global.self() === Global
                && Global.Fast === 1 && Local.Slow === 2 && Global.self().Slow === 2;
        )js",
            &local);
        QVERIFY(!script->error());
        QVERIFY(script->evaluate("ok")->toBool());
    }

    void connectsSignalsAutomatically()
    {
        Host local;
        const auto script = run(R"js(
            var got = null;
            function fired(n) { got = n; }
        )js",
            &local, Qross::AutoConnectSignals);
        QVERIFY(!script->error());
        Q_EMIT local.fired(7);
        Q_EMIT local.named(QStringLiteral("ignored"));
        QCOMPARE(script->evaluate("got")->toInt(), 7);
    }

    void connectsSignalsToFunctionsOfTheScriptOnly()
    {
        Host local;
        const auto script = run(R"js(
            var named = 1;
            Object.defineProperty(this, 'fired', { value: function(n) {} });
        )js",
            &local, Qross::AutoConnectSignals);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("typeof print")->toString(), QStringLiteral("function"));
        QCOMPARE(local.printers(), 0);
        QCOMPARE(local.listeners(), 0);
    }

    void connectsSignalsOfManagerObjects()
    {
        Host shared;
        m_manager.addObject(&shared, QStringLiteral("Shared"), Qross::AutoConnectSignals);
        const auto script = run(R"js(
            var got = null;
            function fired(n) { got = n; }
        )js");
        m_manager.removeObject(QStringLiteral("Shared"));
        QVERIFY2(!script->error(), describe(*script).constData());
        Q_EMIT shared.fired(5);
        QCOMPARE(script->evaluate("got")->toInt(), 5);
    }

    void dropsAutomaticConnectionsWithTheScript()
    {
        Host local;
        auto script = run(R"js(
            var global = this;
            var got = [];
            function fired(n) { got.push(n, this === global); }
        )js",
            &local, Qross::AutoConnectSignals);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(local.listeners(), 1);
        Q_EMIT local.fired(1);
        QCOMPARE(script->evaluate("got")->toList(), QVariantList({ 1, true }));

        (void)script->run();
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(local.listeners(), 1);
        Q_EMIT local.fired(2);
        QCOMPARE(script->evaluate("got")->toList(), QVariantList({ 2, true }));

        script->reset();
        QCOMPARE(local.listeners(), 0);
        (void)script->run();
        QCOMPARE(local.listeners(), 1);
        script.reset();
        QCOMPARE(local.listeners(), 0);
        Q_EMIT local.fired(3);
    }

    void letsScriptsUndoAutomaticConnections()
    {
        Host local;
        const auto script = run(R"js(
            var got = [];
            function fired(n) { got.push(n); Local.fired.disconnect(fired); }
        )js",
            &local, Qross::AutoConnectSignals);
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(local.listeners(), 1);
        Q_EMIT local.fired(1);
        QCOMPARE(local.listeners(), 0);
        Q_EMIT local.fired(2);
        QCOMPARE(script->evaluate("got")->toList(), QVariantList({ 1 }));
    }

    void dropsConnectionsOfInterruptedEngines()
    {
        Host local;
        const auto script = run("function fired(n) {}", &local, Qross::AutoConnectSignals);
        QVERIFY2(!script->error(), describe(*script).constData());
        QObject* engine = nullptr;
        QVERIFY(QMetaObject::invokeMethod(script->context(), "engine", Q_RETURN_ARG(QObject*, engine)));
        auto* const jsEngine = qobject_cast<QJSEngine*>(engine);
        QVERIFY(jsEngine);

        jsEngine->setInterrupted(true);
        script->reset();
        QCOMPARE(local.listeners(), 0);
    }

    void forgetsSendersThatDieFirst()
    {
        QTest::failOnWarning();
        auto local = std::make_unique<Host>();
        const auto script = run("function fired(n) {}", local.get(), Qross::AutoConnectSignals);
        QVERIFY2(!script->error(), describe(*script).constData());
        local.reset();
        script->reset();
        QVERIFY2(script->run(), describe(*script).constData());
    }

    void deliversSignalsOfSendersOnOtherThreads()
    {
        QThread thread;
        auto* const remote = new Host;
        remote->moveToThread(&thread);
        thread.start();
        const auto stop = qScopeGuard([&thread, remote] {
            remote->deleteLater();
            thread.quit();
            thread.wait();
        });
        const auto script = run(R"js(
            var got = [];
            function fired(n) { got.push(n); }
        )js",
            remote, Qross::AutoConnectSignals);
        QVERIFY2(!script->error(), describe(*script).constData());
        QMetaObject::invokeMethod(remote, [remote] { Q_EMIT remote->fired(9); }, Qt::BlockingQueuedConnection);
        // The handler has to wait for this thread, the one of the engine.
        QCOMPARE(script->evaluate("got")->toList(), QVariantList());
        QCoreApplication::processEvents();
        QCOMPARE(script->evaluate("got")->toList(), QVariantList({ 9 }));
    }

    void keepsPublishedObjectsAlive()
    {
        QPointer<Host> orphan = new Host;
        const auto script = run(R"js(
            var copy = Local.self();
            copy = null;
            gc();
        )js",
            orphan);
        QVERIFY(!script->error());
        (void)script->evaluate("gc()");
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(orphan);
        delete orphan;
    }

    void wrapsScriptObjects()
    {
        const auto script = run(R"js(
            function Counter(start) { this.n = start; this.next = function() { return ++this.n; }; }
            class Greeter { greet(name) { return 'hi ' + name; } }
            var counter = new Counter(41);
            var results = {
                first: Global.call(counter, 'next'),
                second: Global.call(counter, 'next'),
                greeting: Global.call(new Greeter(), 'greet', ['bob']),
                methods: Global.methods(new Greeter()),
                plain: Global.call({ twice: function(x) { return x * 2; } }, 'twice', [21]),
                nullObject: Global.isNull(null),
                missing: Global.call(counter, 'nope'),
            };
        )js");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("results.first")->toInt(), 42);
        QCOMPARE(script->evaluate("results.second")->toInt(), 43);
        QCOMPARE(script->evaluate("results.greeting")->toString(), QStringLiteral("hi bob"));
        QCOMPARE(script->evaluate("results.methods")->toStringList(), QStringList(QStringLiteral("greet")));
        QCOMPARE(script->evaluate("results.plain")->toInt(), 42);
        QCOMPARE(script->evaluate("results.nullObject")->toBool(), true);
        QVERIFY(!script->evaluate("results.missing")->isValid());
    }

    void returnsScriptObjects()
    {
        const auto script = run(R"js(
            var object = { answer: function() { return 42; } };
            var returned = Global.same(object).value();
            var identical = returned === object;
            var answer = returned.answer();
            var empty = Global.same(null).value();
        )js");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("identical")->toBool(), true);
        QCOMPARE(script->evaluate("answer")->toInt(), 42);
        QVERIFY(script->evaluate("empty")->isNull());
    }

    void callsScriptObjectsFromOutside()
    {
        const auto script = run("Global.keep({ answer: function() { return 42; } });");
        QVERIFY(!script->error());
        const Qross::Object::Ptr kept = m_global.kept();
        m_global.forget();
        QVERIFY(kept);
        QCOMPARE(kept->callMethod(QStringLiteral("answer"))->toInt(), 42);

        script->reset();
        QVERIFY(!kept->callMethod(QStringLiteral("answer")));
        QVERIFY(kept->methodNames().isEmpty());
    }

    void reportsCallbacksBeyondTheStack()
    {
        QTest::failOnWarning();
        const auto script = run("var ball = { bounce: function(n) { return Global.relay(ball, 'bounce', [n + 1]); } };");
        QVERIFY2(!script->error(), describe(*script).constData());
        QVERIFY(script->evaluate("ball.bounce(0)"));
        const QStringList failures = m_global.takeFailures();
        QCOMPARE(failures.size(), 1);
        QVERIFY2(failures.first().startsWith(QStringLiteral("RangeError")), qPrintable(failures.first()));
        QCOMPARE(script->evaluate("1 + 1")->toInt(), 2);
    }

    void reportsAnExceptionOnItsWayToACall()
    {
        QTest::failOnWarning();
        // What the engine leaves a slot with when it ran out of stack converting the arguments, which depends on
        // the platform when a script recurses: the slot calls back into the script all the same.
        const auto script = run(R"js(
            var calls = 0;
            function count() { return ++calls; }
            var counter = { count: count };
        )js");
        QVERIFY2(!script->error(), describe(*script).constData());
        m_global.setScript(script.get());
        const auto forget = qScopeGuard([this] { m_global.setScript(nullptr); });

        QVERIFY2(script->evaluate("Global.throwAndRelay(counter, 'count'); Global.throwAndCall('count'); var after = calls;"), describe(*script).constData());
        // Each call reports the exception as its failure and does not run; the script goes on.
        const QString thrown = QStringLiteral("Error: on its way");
        QCOMPARE(m_global.takeFailures(), QStringList({ thrown, thrown }));
        QCOMPARE(script->evaluate("after")->toInt(), 0);
        QCOMPARE(script->evaluate("Global.relay(counter, 'count') + self.name().length")->toInt(), 4);
    }

    void startsAfreshOnRerun()
    {
        const auto script = run(R"js(
            var runs = (typeof runs === 'number' ? runs : 0) + 1;
            let fresh = true;
        )js");
        QVERIFY(!script->error());
        (void)script->run();
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("runs")->toInt(), 1);
    }

    void resetsFromStarted()
    {
        Host local;
        const auto script = run("var late = typeof Late !== 'undefined';");
        QVERIFY2(!script->error(), describe(*script).constData());
        QCOMPARE(script->evaluate("late")->toBool(), false);

        connect(script.get(), &Qross::Script::started, script.get(), [&] {
            script->reset();
            script->addObject(&local, QStringLiteral("Late"));
        });
        QVERIFY2(script->run(), describe(*script).constData());
        QCOMPARE(script->evaluate("late")->toBool(), true);
    }

    void exposesTheEngine()
    {
        const auto script = run("var answer = 42;");
        QObject* engine = nullptr;
        QVERIFY(QMetaObject::invokeMethod(script->context(), "engine", Q_RETURN_ARG(QObject*, engine)));
        auto* const jsEngine = qobject_cast<QJSEngine*>(engine);
        QVERIFY(jsEngine);
        QCOMPARE(jsEngine->evaluate(QStringLiteral("answer")).toInt(), 42);
    }

    void servesSeveralManagers()
    {
        Qross::Manager other;
        Host elsewhere;
        other.addObject(&elsewhere, QStringLiteral("Elsewhere"));
        const QByteArray code = "var seen = [typeof Global, typeof Elsewhere]; function answer() { return seen; }";

        Qross::Script there(other, { .source = Qross::Code { code }, .interpreter = QStringLiteral("javascript") });
        QVERIFY2(there.run(), describe(there).constData());
        const auto here = run(code);
        QVERIFY2(!here->error(), describe(*here).constData());
        QCOMPARE(there.call(QStringLiteral("answer"))->toStringList(), QStringList({ QStringLiteral("undefined"), QStringLiteral("object") }));
        QCOMPARE(here->call(QStringLiteral("answer"))->toStringList(), QStringList({ QStringLiteral("object"), QStringLiteral("undefined") }));
    }

    void outlivesItsManager()
    {
        auto manager = std::make_unique<Qross::Manager>();
        Host local;
        Qross::Script script(*manager, { .source = Qross::Code { "Local.keep({ answer: function() { return 42; } }); function answer() { return 42; }" }, .interpreter = QStringLiteral("javascript"), .objects = { { &local, QStringLiteral("Local") } } });
        QVERIFY2(script.run(), describe(script).constData());
        QCOMPARE(script.call(QStringLiteral("answer"))->toInt(), 42);
        QVERIFY(script.context());

        manager.reset();
        QVERIFY(!script.manager());
        QVERIFY(!script.context());
        const QString gone = QStringLiteral("The Manager of this script is gone");
        const auto call = script.call(QStringLiteral("answer"));
        QVERIFY(!call);
        QCOMPARE(call.error().message, gone);
        const auto rerun = script.run();
        QVERIFY(!rerun);
        QCOMPARE(rerun.error().message, gone);
        QVERIFY(script.functionNames().isEmpty());

        // The engine belongs to the script, so what it handed out lasts until the script lets go of it.
        QCOMPARE(local.kept()->callMethod(QStringLiteral("answer"))->toInt(), 42);
        script.reset();
        QVERIFY(!local.kept()->callMethod(QStringLiteral("answer")));
    }
};

QTEST_MAIN(tst_JavaScript)
#include "tst_javascript.moc"
