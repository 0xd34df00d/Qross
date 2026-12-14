/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include <qross/core/manager.h>
#include <memory>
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
};

QTEST_GUILESS_MAIN(tst_Manager)
#include "tst_manager.moc"
