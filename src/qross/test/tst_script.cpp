/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include <qross/core/manager.h>
#include <qross/core/script.h>
#include <memory>
#include <optional>
#include <QtCore/QMap>
#include <QtTest/QSignalSpy>
#include <QtTest/QTest>

class tst_Script : public QObject
{
    Q_OBJECT

    Qross::Manager m_manager;

    static QMap<QString, QObject*> objects(const Qross::Script& script)
    {
        QMap<QString, QObject*> result;
        for (const Qross::Published& published : script.publishedObjects())
            result.insert(published.name, published.object);
        return result;
    }
private Q_SLOTS:
    void finishesWithoutAnInterpreter()
    {
        Qross::Script script(m_manager, { .source = Qross::Code { "1", QStringLiteral("unknown") }, .interpreter = QStringLiteral("unknown") });
        QSignalSpy started(&script, &Qross::Script::started);
        QSignalSpy finished(&script, &Qross::Script::finished);
        std::optional<Qross::Error> seen;
        connect(&script, &Qross::Script::finished, &script, [&] { seen = script.error(); });

        const auto result = script.run();
        QVERIFY(!result);
        QVERIFY2(result.error().message.contains(QStringLiteral("unknown")), qPrintable(result.error().message));
        QCOMPARE(started.count(), 1);
        QCOMPARE(finished.count(), 1);
        QVERIFY(seen);
        QCOMPARE(seen->message, result.error().message);
    }

    void finishesWithoutAFile()
    {
        Qross::Script script(m_manager, { .source = Qross::File { QStringLiteral("/nonexistent/unknown.js") }, .interpreter = QStringLiteral("unknown") });
        QSignalSpy started(&script, &Qross::Script::started);
        QSignalSpy finished(&script, &Qross::Script::finished);
        std::optional<Qross::Error> seen;
        connect(&script, &Qross::Script::finished, &script, [&] { seen = script.error(); });

        const auto result = script.run();
        QVERIFY(!result);
        QVERIFY2(result.error().message.startsWith(QStringLiteral("Cannot read")), qPrintable(result.error().message));
        QCOMPARE(started.count(), 1);
        QCOMPARE(finished.count(), 1);
        QVERIFY(seen);
        QCOMPARE(seen->message, result.error().message);
    }

    void seesTheObjectsOfItsManager()
    {
        Qross::Manager other;
        QObject shared;
        QObject own;
        other.addObject(&shared, QStringLiteral("Shared"));

        const Qross::Script script(m_manager, { .source = Qross::Code { "1" }, .interpreter = QStringLiteral("unknown") });
        const Qross::Script elsewhere(other, { .source = Qross::Code { "1" }, .interpreter = QStringLiteral("unknown"), .objects = { { &own, QStringLiteral("Own") } } });
        QCOMPARE(script.manager(), &m_manager);
        QCOMPARE(elsewhere.manager(), &other);
        QCOMPARE(objects(script), (QMap<QString, QObject*> { { QStringLiteral("Qross"), &m_manager } }));
        QCOMPARE(objects(elsewhere), (QMap<QString, QObject*> { { QStringLiteral("Qross"), &other }, { QStringLiteral("Shared"), &shared }, { QStringLiteral("Own"), &own } }));
    }

    void failsOnceItsManagerIsGone()
    {
        auto manager = std::make_unique<Qross::Manager>();
        QObject own;
        Qross::Script script(*manager, { .source = Qross::Code { "1" }, .interpreter = QStringLiteral("unknown"), .objects = { { &own, QStringLiteral("Own") } } });
        QSignalSpy started(&script, &Qross::Script::started);
        QSignalSpy finished(&script, &Qross::Script::finished);

        manager.reset();
        QVERIFY(!script.manager());
        const QString gone = QStringLiteral("The Manager of this script is gone");

        const auto run = script.run();
        QVERIFY(!run);
        QCOMPARE(run.error().message, gone);
        QCOMPARE(started.count(), 1);
        QCOMPARE(finished.count(), 1);
        const auto call = script.call(QStringLiteral("function"));
        QVERIFY(!call);
        QCOMPARE(call.error().message, gone);
        const auto value = script.evaluate("1");
        QVERIFY(!value);
        QCOMPARE(value.error().message, gone);
        script.reset();
        QVERIFY(!script.error());
        QVERIFY(script.functionNames().isEmpty());
        QVERIFY(script.error());
        QCOMPARE(script.error()->message, gone);

        QVERIFY(!script.context());
        QCOMPARE(script.option(QStringLiteral("qml"), 7).toInt(), 7);
        QCOMPARE(objects(script), (QMap<QString, QObject*> { { QStringLiteral("Own"), &own } }));
    }
};

QTEST_GUILESS_MAIN(tst_Script)
#include "tst_script.moc"
