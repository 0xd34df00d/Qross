/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

// The JavaScript backend runs scripts in a QML engine, so a script can
// make QML objects. This host does nothing to make that happen.
//
//     example_qml qml.js

#include <qross/core/manager.h>
#include <qross/core/script.h>
#include <iostream>
#include <QtCore/QCoreApplication>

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

    Console console;
    Qross::Manager manager;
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
