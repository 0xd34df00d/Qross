/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include <qross/core/number.h>
#include <cmath>
#include <limits>
#include <QtCore/QDate>
#include <QtTest/QTest>

enum class Narrow : quint8
{
};
Q_DECLARE_METATYPE(Narrow)

enum class Signed : qint8
{
};
Q_DECLARE_METATYPE(Signed)

class tst_Number : public QObject
{
    Q_OBJECT

    template<typename T>
    static void add(const char* name, const QVariant& value, bool fits)
    {
        QTest::newRow(name) << value << QMetaType::fromType<T>() << fits;
    }
private Q_SLOTS:
    void fitsNumber_data()
    {
        QTest::addColumn<QVariant>("value");
        QTest::addColumn<QMetaType>("type");
        QTest::addColumn<bool>("fits");

        const qlonglong intMin = std::numeric_limits<int>::min();
        const qlonglong intMax = std::numeric_limits<int>::max();
        add<int>("int, highest", intMax, true);
        add<int>("int, above", intMax + 1, false);
        add<int>("int, lowest", intMin, true);
        add<int>("int, below", intMin - 1, false);
        add<int>("int, unsigned above", qulonglong(intMax) + 1, false);
        add<uint>("uint, highest", qlonglong(std::numeric_limits<uint>::max()), true);
        add<uint>("uint, above", qlonglong(std::numeric_limits<uint>::max()) + 1, false);
        add<uint>("uint, negative", -1, false);
        add<short>("short, highest", 32767, true);
        add<short>("short, above", 32768, false);
        add<short>("short, lowest", -32768, true);
        add<short>("short, below", -32769, false);
        add<uchar>("uchar, highest", 255, true);
        add<uchar>("uchar, above", 256, false);
        add<uchar>("uchar, negative", -1, false);
        add<signed char>("signed char, highest", 127, true);
        add<signed char>("signed char, above", 128, false);
        add<qlonglong>("qlonglong, highest", std::numeric_limits<qlonglong>::max(), true);
        add<qlonglong>("qlonglong, lowest", std::numeric_limits<qlonglong>::min(), true);
        add<qlonglong>("qlonglong, unsigned above", qulonglong(std::numeric_limits<qlonglong>::max()) + 1, false);
        add<qulonglong>("qulonglong, highest", std::numeric_limits<qulonglong>::max(), true);
        add<qulonglong>("qulonglong, negative", -1, false);
        add<int>("bool", true, true);

        add<Narrow>("unsigned enumeration, highest", 255, true);
        add<Narrow>("unsigned enumeration, above", 256, false);
        add<Narrow>("unsigned enumeration, negative", -1, false);
        add<Signed>("signed enumeration, lowest", -128, true);
        add<Signed>("signed enumeration, below", -129, false);
        add<Signed>("signed enumeration, above", 128, false);

        add<int>("double, rounds down to the highest", 2147483647.4, true);
        add<int>("double, rounds up beyond the highest", 2147483647.5, false);
        add<int>("double, rounds up to the lowest", -2147483648.4, true);
        add<int>("double, rounds down beyond the lowest", -2147483648.5, false);
        add<int>("double, huge", 1e100, false);
        add<int>("double, not a number", std::nan(""), false);
        add<int>("double, infinite", std::numeric_limits<double>::infinity(), false);
        add<int>("double, negative infinite", -std::numeric_limits<double>::infinity(), false);
        add<uint>("double, negative for unsigned", -1.0, false);
        add<uint>("double, rounds to zero", -0.4, true);
        add<int>("float", 1e30f, false);
        add<qulonglong>("double, within qint64", 0x1p62, true);
        add<qulonglong>("double, beyond qint64", 0x1p63, false);
        add<qlonglong>("double, lowest qint64", -0x1p63, false);

        add<int>("string, fits", QStringLiteral("42"), true);
        add<int>("string, above", QStringLiteral("99999999999"), false);
        add<short>("string, above short", QStringLiteral("70000"), false);
        add<qulonglong>("string, highest qulonglong", QStringLiteral("18446744073709551615"), true);
        add<int>("string, no number", QStringLiteral("abc"), true);
        add<uint>("string, no unsigned number", QStringLiteral("-1"), true);
        add<int>("byte array, fits", QByteArray("42"), true);
        add<int>("byte array, above", QByteArray("99999999999"), false);

        add<double>("double holds any integer", std::numeric_limits<qulonglong>::max(), true);
        add<float>("float takes any double", 1e100, true);
        add<bool>("bool takes any number", 1e100, true);
        add<QString>("string takes any number", 1e100, true);
        add<int>("no number", QDate(2026, 1, 2), true);
        add<int>("list", QVariantList { 1e100 }, true);
    }

    void fitsNumber()
    {
        QFETCH(QVariant, value);
        QFETCH(QMetaType, type);
        QFETCH(bool, fits);
        QCOMPARE(Qross::fitsNumber(value, type), fits);
    }
};

QTEST_GUILESS_MAIN(tst_Number)
#include "tst_number.moc"
