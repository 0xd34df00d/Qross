/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

// Signals: a script connects to them, has its functions connected for it,
// and emits them.
//
//     example_signals signals.rb

#include <qross/core/manager.h>
#include <qross/core/script.h>
#include <iostream>
#include <QtCore/QCoreApplication>

class Thermostat : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int temperature READ temperature WRITE setTemperature NOTIFY temperatureChanged)

    int m_temperature = 20;
public:
    int temperature() const { return m_temperature; }
public Q_SLOTS:
    void setTemperature(int temperature)
    {
        if (temperature == m_temperature)
            return;
        m_temperature = temperature;
        Q_EMIT temperatureChanged(temperature);
        if (temperature > 30)
            Q_EMIT overheated(temperature);
    }

    void say(const QString& text) { std::cout << qPrintable(text) << std::endl; }
Q_SIGNALS:
    void temperatureChanged(int temperature);
    void overheated(int temperature);
    void reset();
};

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    if (argc != 2)
    {
        std::cerr << "Usage: " << argv[0] << " script" << std::endl;
        return 2;
    }

    Thermostat thermostat;
    QObject::connect(&thermostat, &Thermostat::reset, [&thermostat] {
        std::cout << "C++ resets the thermostat" << std::endl;
        thermostat.setTemperature(20);
    });

    Qross::Manager manager;
    // An object of this script alone. AutoConnectSignals connects each of its signals to the function of that
    // name, if the script defines one.
    const Qross::Config config {
        .source = Qross::File { QString::fromLocal8Bit(argv[1]) },
        .objects = { { &thermostat, QStringLiteral("Thermostat"), Qross::AutoConnectSignals } },
    };
    Qross::Script script(manager, config);
    if (const auto result = script.run(); !result)
    {
        std::cerr << qPrintable(result.error().toString()) << std::endl;
        return 1;
    }

    // The script has run to its end; what it connected stays connected for as long as it lives.
    thermostat.setTemperature(25);
    thermostat.setTemperature(35);
    std::cout << "The temperature is " << thermostat.temperature() << std::endl;
    return 0;
}

#include "main.moc"
