/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

// A host for plugins in any of the languages: it takes every file of a
// directory, lets each script introduce itself and calls what it offers.
// The host never asks what language a plugin is written in.
//
//     example_plugins plugins

#include <qross/core/manager.h>
#include <qross/core/script.h>
#include <iostream>
#include <memory>
#include <vector>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>

/// What a plugin tells about itself; each script gets one of its own.
class Info : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString title MEMBER m_title)

    QString m_title;
public:
    QString title() const { return m_title; }
};

/// A plugin that is loaded: the script and the object it was given, which has to outlive it.
struct Plugin
{
    Info info;
    std::unique_ptr<Qross::Script> script;
};

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    if (argc != 2)
    {
        std::cerr << "Usage: " << argv[0] << " directory" << std::endl;
        return 2;
    }

    Qross::Manager manager;
    std::vector<std::unique_ptr<Plugin>> plugins;
    const QFileInfoList files = QDir(QString::fromLocal8Bit(argv[1])).entryInfoList(QDir::Files, QDir::Name);
    for (const QFileInfo& file : files)
    {
        const std::string name = file.fileName().toStdString();
        // The Manager knows which files its interpreters claim.
        if (manager.interpreterNameForFile(file.fileName()).isEmpty())
        {
            std::cout << name << ": no interpreter for this file" << std::endl;
            continue;
        }

        auto plugin = std::make_unique<Plugin>();
        const Qross::Config config {
            .source = Qross::File { file.absoluteFilePath() },
            .objects = { { &plugin->info, QStringLiteral("Plugin") } },
        };
        plugin->script = std::make_unique<Qross::Script>(manager, config);
        // A script that fails says why and where, and takes nothing else down with it.
        if (const auto result = plugin->script->run(); !result)
        {
            std::cout << name << ": failed in line " << result.error().line << ": " << qPrintable(result.error().message) << std::endl;
            continue;
        }
        std::cout << name << " (" << qPrintable(plugin->script->interpreter()) << ") is \"" << qPrintable(plugin->info.title()) << "\"" << std::endl;
        plugins.push_back(std::move(plugin));
    }

    // The scripts stay loaded, with everything they defined, until the host lets go of them.
    const QString text = QStringLiteral("Hello Qross");
    for (const auto& plugin : plugins)
    {
        const std::string title = plugin->info.title().toStdString();
        if (!plugin->script->functionNames().contains(QStringLiteral("transform")))
        {
            std::cout << title << " offers no transform()" << std::endl;
            continue;
        }
        const auto answer = plugin->script->call(QStringLiteral("transform"), { text });
        std::cout << title << ": " << qPrintable(answer ? answer->toString() : answer.error().message) << std::endl;
    }
    return 0;
}

#include "main.moc"
