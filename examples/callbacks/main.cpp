/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

// Calls in the other direction: C++ calls the methods of an object a
// script hands it, and the functions the script defines.
//
//     example_callbacks callbacks.py

#include <qross/core/manager.h>
#include <qross/core/object.h>
#include <qross/core/script.h>
#include <iostream>
#include <QtCore/QCoreApplication>

class Inventory : public QObject
{
    Q_OBJECT

    const QList<std::pair<QString, int>> m_items { { QStringLiteral("apples"), 3 }, { QStringLiteral("pears"), 5 } };
public Q_SLOTS:
    /// A slot that takes a Qross::Object::Ptr takes any object of a script.
    void each(Qross::Object::Ptr visitor)
    {
        for (const auto& [name, count] : m_items)
            if (const auto result = visitor->callMethod(QStringLiteral("visit"), { name, count }); !result)
                std::cerr << qPrintable(result.error().toString()) << std::endl;
    }

    void say(const QString& text) { std::cout << qPrintable(text) << std::endl; }
};

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    if (argc != 2)
    {
        std::cerr << "Usage: " << argv[0] << " script" << std::endl;
        return 2;
    }

    Inventory inventory;
    Qross::Manager manager;
    manager.addObject(&inventory, QStringLiteral("Inventory"));

    Qross::Script script(manager, { .source = Qross::File { QString::fromLocal8Bit(argv[1]) } });
    if (const auto result = script.run(); !result)
    {
        std::cerr << qPrintable(result.error().toString()) << std::endl;
        return 1;
    }

    // What the script left behind is there to ask and to call.
    std::cout << "The script defines: " << qPrintable(script.functionNames().join(QStringLiteral(", "))) << std::endl;
    const auto report = script.call(QStringLiteral("report"), { QStringLiteral("items") });
    if (!report)
    {
        std::cerr << qPrintable(report.error().toString()) << std::endl;
        return 1;
    }
    std::cout << "report() answers: " << qPrintable(report->toString()) << std::endl;
    return 0;
}

#include "main.moc"
