/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

// The smallest host: one object, published to one script.
//
//     example_hello hello.py

#include <qross/core/manager.h>
#include <qross/core/script.h>
#include <iostream>
#include <QtCore/QCoreApplication>

/// What the scripts work with. Nothing in it knows of Qross.
class Lamp : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int brightness MEMBER m_brightness)
    Q_PROPERTY(bool on READ isOn)

    int m_brightness = 0;
    bool m_on = false;
public:
    enum Level
    {
        Dim = 20,
        Bright = 100
    };
    Q_ENUM(Level)

    bool isOn() const { return m_on; }
public Q_SLOTS:
    void toggle() { m_on = !m_on; }
    QString describe() const { return QStringLiteral("%1 at %2").arg(m_on ? QStringLiteral("on") : QStringLiteral("off")).arg(m_brightness); }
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

    Lamp lamp;
    lamp.setObjectName(QStringLiteral("Lamp"));

    // The Manager finds the interpreters. Every script made for it sees its objects, each under its object name.
    Qross::Manager manager;
    manager.addObject(&lamp);

    // The extension of the file decides the language.
    Qross::Script script(manager, { .source = Qross::File { QString::fromLocal8Bit(argv[1]) } });
    if (const auto result = script.run(); !result)
    {
        std::cerr << qPrintable(result.error().toString()) << std::endl;
        return 1;
    }

    std::cout << "C++ finds the lamp " << qPrintable(lamp.describe()) << std::endl;
    return 0;
}

#include "main.moc"
