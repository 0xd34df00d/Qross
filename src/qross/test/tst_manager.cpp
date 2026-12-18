/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include <qross/core/interpreter.h>
#include <qross/core/manager.h>
#include <qross/core/script.h>
#include <memory>
#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QScopeGuard>
#include <QtCore/QTemporaryDir>
#include <QtTest/QTest>

namespace
{
    class CountedHandler : public Qross::MetaTypeHandler
    {
        int& m_alive;
    public:
        explicit CountedHandler(int& alive)
            : m_alive(alive)
        {
            ++m_alive;
        }

        ~CountedHandler() override { --m_alive; }
    };

    QVariant nothing(void*)
    {
        return {};
    }

    /// The interpreter plugins among the libraries this process has loaded, as /proc lists them.
    QStringList loadedPlugins()
    {
        QStringList plugins;
        QFile maps(QStringLiteral("/proc/self/maps"));
        if (!maps.open(QIODevice::ReadOnly))
            return plugins;
        const QByteArray libraries = maps.readAll();
        for (const char* const plugin : { QROSS_PYTHON_LIBRARY, QROSS_RUBY_LIBRARY, QROSS_JAVASCRIPT_LIBRARY })
            if (libraries.contains(plugin))
                plugins << QString::fromLatin1(plugin);
        return plugins;
    }
}

class tst_Manager : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void deletesTheTypeHandlersItReplaces()
    {
        int alive = 0;
        {
            Qross::Manager manager;
            auto* const first = new CountedHandler(alive);
            manager.registerMetaTypeHandler("Thing", first);
            manager.registerMetaTypeHandler("Thing", first);
            QCOMPARE(alive, 1);
            QCOMPARE(manager.metaTypeHandler("Thing"), first);

            auto* const second = new CountedHandler(alive);
            manager.registerMetaTypeHandler("Thing", second);
            QCOMPARE(alive, 1);
            QCOMPARE(manager.metaTypeHandler("Thing"), second);

            manager.registerMetaTypeHandler("Thing", nothing);
            QCOMPARE(alive, 0);
            QVERIFY(manager.hasHandlerAssigned("Thing"));

            manager.registerMetaTypeHandler("Other", new CountedHandler(alive));
            manager.registerMetaTypeHandler("Other", static_cast<Qross::MetaTypeHandler*>(nullptr));
            QCOMPARE(alive, 0);
            QVERIFY(!manager.hasHandlerAssigned("Other"));
            QVERIFY(!manager.metaTypeHandler("Other"));

            manager.registerMetaTypeHandler("Last", new CountedHandler(alive));
            QCOMPARE(alive, 1);
        }
        QCOMPARE(alive, 0);
    }

    void keepsItsSettings()
    {
        QObject parent;
        const Qross::Manager plain(&parent);
        QCOMPARE(plain.parent(), &parent);
        QVERIFY(plain.settings().ruby.crashHandlers);
        QCOMPARE(plain.settings().python.uncaught, Qross::PythonSettings::Uncaught::Logged);
        QCOMPARE(plain.settings().python.exit, Qross::PythonSettings::Exit::Reported);

        const Qross::Manager quiet({ .python = { .uncaught = Qross::PythonSettings::Uncaught::Printed, .exit = Qross::PythonSettings::Exit::Obeyed }, .ruby = { .crashHandlers = false } }, &parent);
        QCOMPARE(quiet.parent(), &parent);
        QVERIFY(!quiet.settings().ruby.crashHandlers);
        QCOMPARE(quiet.settings().python.uncaught, Qross::PythonSettings::Uncaught::Printed);
        QCOMPARE(quiet.settings().python.exit, Qross::PythonSettings::Exit::Obeyed);
    }

    void reportsPluginsThatDoNotLoad()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString file = directory.filePath(QStringLiteral(QROSS_RUBY_LIBRARY QROSS_PLUGIN_SUFFIX));
        QFile plugin(file);
        QVERIFY(plugin.open(QIODevice::WriteOnly));
        plugin.write("not a library");
        plugin.close();

        const bool wasSet = qEnvironmentVariableIsSet("QROSS_PLUGIN_PATH");
        const QByteArray paths = qgetenv("QROSS_PLUGIN_PATH");
        const auto restore = qScopeGuard([wasSet, paths] {
            if (wasSet)
                qputenv("QROSS_PLUGIN_PATH", paths);
            else
                qunsetenv("QROSS_PLUGIN_PATH");
        });
        qputenv("QROSS_PLUGIN_PATH", QFile::encodeName(directory.path()));

        Qross::Manager manager;
        QVERIFY(manager.interpreters().contains(QStringLiteral("ruby")));
        QVERIFY(manager.hasInterpreter(QStringLiteral("ruby")));
        QCOMPARE(manager.interpreterNameForFile(QStringLiteral("script.rb")), QStringLiteral("ruby"));

        Qross::Script script(manager, { .source = Qross::Code { "1" }, .interpreter = QStringLiteral("ruby") });
        const auto result = script.run();
        QVERIFY(!result);
        QVERIFY2(result.error().message.contains(QStringLiteral("\"ruby\"")), qPrintable(result.error().message));
        QVERIFY2(result.error().message.contains(file), qPrintable(result.error().message));
        QCOMPARE(script.run().error().message, result.error().message);

        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QRegularExpression::escape(file)));
        QVERIFY(!manager.interpreter(QStringLiteral("ruby")));
    }

    void loadsAPluginWhenItsInterpreterIsFirstUsed()
    {
#ifndef Q_OS_LINUX
        QSKIP("Tells the libraries of the process from /proc");
#endif
        // Settings for an interpreter are the Manager's to keep until that interpreter starts.
        Qross::Manager manager({ .ruby = { .crashHandlers = false } });
        const QStringList found = manager.interpreters();
        if (found.isEmpty())
            QSKIP("No interpreter plugin in the search paths");
        QCOMPARE(loadedPlugins(), QStringList());

        // Nor does it take the plugin to describe an interpreter.
        for (const QString& name : found)
        {
            Qross::InterpreterInfo* const info = manager.interpreterInfo(name);
            QVERIFY(info);
            QVERIFY(!info->wildcard().isEmpty());
        }
        QCOMPARE(loadedPlugins(), QStringList());

        // JavaScript where there is a choice: it can serve again in this process once this Manager is gone.
        const QString name = found.contains(QStringLiteral("javascript")) ? QStringLiteral("javascript") : found.first();
        QVERIFY(manager.interpreter(name));
        QCOMPARE(loadedPlugins().size(), 1);
        QCOMPARE(manager.interpreter(name), manager.interpreter(name));
    }
};

QTEST_GUILESS_MAIN(tst_Manager)
#include "tst_manager.moc"
