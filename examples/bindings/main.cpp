/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

// A Python script that works on a window of the application with PySide6
// or PyQt6. The host knows of neither: it publishes its objects as always.
//
//     example_bindings bindings.py

#include <qross/core/manager.h>
#include <qross/core/script.h>
#include <iostream>
#include <QtGui/QFont>
#include <QtWidgets/QApplication>
#include <QtWidgets/QLabel>
#include <QtWidgets/QVBoxLayout>

class Host : public QObject
{
    Q_OBJECT
public Q_SLOTS:
    void adopt(QLabel* label)
    {
        std::cout << "C++ gets a " << label->metaObject()->className() << " saying \"" << qPrintable(label->text()) << "\"" << std::endl;
    }

    int points(const QFont& font) { return font.pointSize(); }
    QFont font() { return QFont(QStringLiteral("Sans"), 11); }
    void say(const QString& text) { std::cout << qPrintable(text) << std::endl; }
};

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    if (argc != 2)
    {
        std::cerr << "Usage: " << argv[0] << " script" << std::endl;
        return 2;
    }

    QWidget window;
    new QVBoxLayout(&window);
    Host host;

    Qross::Manager manager;
    manager.addObject(&window, QStringLiteral("Window"));
    manager.addObject(&host, QStringLiteral("Host"));

    Qross::Script script(manager, { .source = Qross::File { QString::fromLocal8Bit(argv[1]) } });
    if (const auto result = script.run(); !result)
    {
        // Nothing to show where no binding is installed, which the tests take as a reason to skip this.
        const bool missing = result.error().message.startsWith(QLatin1String("ModuleNotFoundError"));
        (missing ? std::cout : std::cerr) << qPrintable(result.error().message) << std::endl;
        return missing ? 77 : 1;
    }

    std::cout << "The window has " << window.findChildren<QLabel*>().size() << " label" << std::endl;
    return 0;
}

#include "main.moc"
