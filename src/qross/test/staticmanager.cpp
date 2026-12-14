/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include <qross/core/manager.h>
#include <qross/core/script.h>
#include <iostream>
#include <QtCore/QCoreApplication>

/**
 * Runs the script files named on the command line the way a host does that
 * keeps its Manager in a static: the interpreters shut down, and run the
 * exit hooks of the scripts, during static destruction, when the
 * application object is gone. Hosts are asked to destroy the Manager
 * earlier, and the backends have to survive those that do not.
 */
int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    static Qross::Manager manager;
    for (int i = 1; i < argc; ++i)
    {
        Qross::Script script(manager, { .source = Qross::File { QString::fromLocal8Bit(argv[i]) } });
        if (const auto result = script.run(); !result)
        {
            std::cerr << qPrintable(result.error().toString()) << std::endl;
            return 1;
        }
    }
    return 0;
}
