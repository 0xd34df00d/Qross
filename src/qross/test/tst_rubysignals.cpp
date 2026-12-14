/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include <qross/core/interpreter.h>
#include <qross/core/manager.h>
#include <qross/core/object.h>
#include <qross/core/script.h>
#include <csignal>
#include <QtTest/QTest>

class Host : public QObject
{
    Q_OBJECT
Q_SIGNALS:
    void fired(int n);
public Q_SLOTS:
    QVariant call(Qross::Object::Ptr object, const QString& method, const QVariantList& args = QVariantList())
    {
        return object ? object->callMethod(method, args).value_or(QVariant()) : QVariant();
    }
};

/**
 * Ruby starts once in a process, so the setting that hands its crash
 * signals back to the application has a test program of its own.
 */
class tst_RubySignals : public QObject
{
    Q_OBJECT

    static constexpr int crashSignals[] = { SIGSEGV, SIGBUS, SIGILL };

    static QList<void*> crashHandlers()
    {
        QList<void*> handlers;
        for (const int signal : crashSignals)
        {
            struct sigaction action = {};
            sigaction(signal, nullptr, &action);
            handlers << reinterpret_cast<void*>(action.sa_handler);
        }
        return handlers;
    }
private Q_SLOTS:
    void handsCrashSignalsBackOnRequest()
    {
        Qross::Manager manager;
        Qross::InterpreterInfo* const info = manager.interpreterInfo(QStringLiteral("ruby"));
        QVERIFY(info);
        QVERIFY(info->setOption(QStringLiteral("crashHandlers"), false));

        const QList<void*> before = crashHandlers();
        Host local;
        Qross::Script script(manager, { .source = Qross::Code { R"rb(
def fired(n)
  Local.fired(n + 1)
rescue SystemStackError => error
  $stopped ||= [n, error.message]
end

class Ball
  attr_reader :stopped

  def bounce(n)
    Local.call(self, 'bounce', [n + 1])
  rescue SystemStackError => error
    @stopped ||= [n, error.message]
  end
end
)rb" },
                                          .interpreter = QStringLiteral("ruby"),
                                          .objects = { { &local, QStringLiteral("Local"), Qross::AutoConnectSignals } } });
        QVERIFY2(script.run(), script.error() ? qPrintable(script.error()->toString()) : "");
        QCOMPARE(crashHandlers(), before);

#ifdef Q_OS_LINUX
        // Without Ruby's handler nothing but the check of the backend stands between such a script and the end of the process.
        Q_EMIT local.fired(0);
        const QVariantList stopped = script.evaluate("$stopped")->toList();
        QCOMPARE(stopped.value(1).toString(), QStringLiteral("stack level too deep"));
        QCOMPARE_GT(stopped.value(0).toInt(), 100);

        const QVariantList inFiber = script.evaluate("ball = Ball.new\nFiber.new { ball.bounce(0) }.resume\nball.stopped")->toList();
        QCOMPARE(inFiber.value(1).toString(), QStringLiteral("stack level too deep"));
        QCOMPARE_GT(inFiber.value(0).toInt(), 10);

        const QVariantList inEnumerator = script.evaluate("$stopped = nil\nEnumerator.new { |yielder| Local.fired(0); yielder << $stopped }.next")->toList();
        QCOMPARE(inEnumerator.value(1).toString(), QStringLiteral("stack level too deep"));
        QCOMPARE_GT(inEnumerator.value(0).toInt(), 10);
#endif
        QCOMPARE(script.evaluate("1 + 1")->toInt(), 2);
    }
};

QTEST_GUILESS_MAIN(tst_RubySignals)
#include "tst_rubysignals.moc"
