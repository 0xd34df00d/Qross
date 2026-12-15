/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

// A model of Qt, published as it is. Its indexes are values no script
// language has a type for; they pass through the script all the same.
//
//     example_models models.js

#include <qross/core/manager.h>
#include <qross/core/script.h>
#include <iostream>
#include <QtCore/QCoreApplication>
#include <QtCore/QStringListModel>

class Console : public QObject
{
    Q_OBJECT
public Q_SLOTS:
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

    QStringListModel fruits({ QStringLiteral("apple"), QStringLiteral("banana"), QStringLiteral("cherry") });
    QObject::connect(&fruits, &QAbstractItemModel::dataChanged, [&fruits](const QModelIndex& index) {
        std::cout << "C++ sees row " << index.row() << " become " << qPrintable(fruits.data(index).toString()) << std::endl;
    });
    Console console;

    Qross::Manager manager;
    manager.addObject(&fruits, QStringLiteral("Fruits"));
    manager.addObject(&console, QStringLiteral("Out"));

    Qross::Script script(manager, { .source = Qross::File { QString::fromLocal8Bit(argv[1]) } });
    if (const auto result = script.run(); !result)
    {
        std::cerr << qPrintable(result.error().toString()) << std::endl;
        return 1;
    }
    return 0;
}

#include "main.moc"
