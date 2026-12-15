/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

// A JavaScript script that builds a window of its own. That takes the
// widgets option of the script, a backend built with Qt UiTools and an
// application that is a QApplication.
//
//     example_widgets widgets.js show

#include <qross/core/manager.h>
#include <qross/core/script.h>
#include <iostream>
#include <QtWidgets/QApplication>

class Console : public QObject
{
    Q_OBJECT
public Q_SLOTS:
    void say(const QString& text) { std::cout << qPrintable(text) << std::endl; }
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    if (argc < 2)
    {
        std::cerr << "Usage: " << argv[0] << " script [show]" << std::endl;
        return 2;
    }

    Console console;
    Qross::Manager manager;
    manager.addObject(&console, QStringLiteral("Out"));

    const Qross::Config config {
        .source = Qross::File { QString::fromLocal8Bit(argv[1]) },
        .options = { .javascript = { .widgets = true } },
    };
    Qross::Script script(manager, config);
    if (const auto result = script.run(); !result)
    {
        std::cerr << qPrintable(result.error().toString()) << std::endl;
        return 1;
    }

    // The window belongs to the engine of the script, so it is there for as long as the script is.
    return argc > 2 ? app.exec() : 0;
}

#include "main.moc"
