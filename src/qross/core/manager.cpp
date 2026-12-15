/***************************************************************************
 * manager.cpp
 * This file is part of the KDE project
 * copyright (C)2004-2007 by Sebastian Sauer (mail@dipe.org)
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Library General Public License for more details.
 * You should have received a copy of the GNU Library General Public License
 * along with this program; see the file COPYING.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301, USA.
 ***************************************************************************/

#include "manager.h"
#include "interpreter.h"

#include <utility>
#include <QtCore/QObject>
#include <QtCore/QArgument>
#include <QtCore/QRegularExpression>
#include <QtCore/QFileInfo>
#include <QtCore/QDir>
#include <QtCore/QCoreApplication>

using namespace Qross;

namespace Qross
{

    /// @internal
    class Manager::Private
    {
    public:
        /// What the interpreters start with.
        Settings settings;

        /// List of \a InterpreterInfo instances.
        QHash<QString, InterpreterInfo*> interpreterinfos;

        /// List of the interpreter names.
        QStringList interpreters;

        /// Former names of interpreters, still accepted on lookup.
        QHash<QString, QString> aliases;

        /// List with custom handlers for metatypes.
        QHash<QByteArray, MetaTypeHandler*> wrappers;

        /// The objects every script sees.
        PublishedObjects objects;
    };

}

namespace
{
    QStringList librarySearchPaths()
    {
        QStringList paths;
        const QString env = qEnvironmentVariable("QROSS_PLUGIN_PATH");
        if (!env.isEmpty())
            paths += env.split(QDir::listSeparator(), Qt::SkipEmptyParts);
        paths += QStringLiteral(QROSS_INSTALL_LIBDIR);
        paths += QCoreApplication::libraryPaths();
        return paths;
    }

    /// \return the file of the plugin \p library in the first of \p paths that has it, or an empty string.
    QString findPlugin(const QStringList& paths, const char* library)
    {
        const QString file = QLatin1String(library) + QLatin1String(QROSS_PLUGIN_SUFFIX);
        for (const QString& path : paths)
            if (const QFileInfo candidate(QDir(path), file); candidate.isFile())
                return candidate.absoluteFilePath();
        return {};
    }
}

Manager::Manager(QObject* parent)
    : Manager(Settings {}, parent)
{
}

Manager::Manager(const Settings& settings, QObject* parent)
    : QObject(parent)
    , d(new Private())
{
    d->settings = settings;
    setObjectName("Qross");

    // A plugin is only looked for here. Its InterpreterInfo loads it when the interpreter is first asked for,
    // so that an application does not carry the runtimes of languages none of its scripts use.
    const QStringList paths = librarySearchPaths();
    const auto add = [&](const char* name, const char* library, const char* wildcard, const QStringList& mimetypes, const QVariantMap& options = {}) {
        const QString file = findPlugin(paths, library);
        if (!file.isEmpty())
            d->interpreterinfos.insert(name, new InterpreterInfo(this, name, file, wildcard, mimetypes, options));
    };
    add("python", QROSS_PYTHON_LIBRARY, "*.py", { "text/x-python" });
    add("ruby", QROSS_RUBY_LIBRARY, "*.rb", { "application/x-ruby", "text/x-ruby" });
    add("javascript", QROSS_JAVASCRIPT_LIBRARY, "*.js *.es", { "text/javascript", "application/javascript", "application/ecmascript" }, { { QStringLiteral("qml"), true } });
    d->aliases.insert("qtscript", "javascript");

    d->interpreters = d->interpreterinfos.keys();
    d->interpreters.sort();

    // publish ourself.
    d->objects.add(this, QStringLiteral("Qross"));
}

Manager::~Manager()
{
    // Out of the lookup first: an exit hook that asks for an interpreter finds none instead of a dying one.
    const QHash<QString, InterpreterInfo*> infos = std::exchange(d->interpreterinfos, {});
    for (const QString& name : std::as_const(d->interpreters))
        delete infos.value(name);
    // After the interpreters, so that their exit hooks convert as the scripts did.
    qDeleteAll(d->wrappers);
    delete d;
}

const Settings& Manager::settings() const
{
    return d->settings;
}

bool Manager::hasInterpreter(const QString& name) const
{
    return interpreterInfo(name) != nullptr;
}

InterpreterInfo* Manager::interpreterInfo(const QString& name) const
{
    return d->interpreterinfos.value(d->aliases.value(name, name));
}

QString Manager::interpreterNameForFile(const QString& file) const
{
    for (QHash<QString, InterpreterInfo*>::Iterator it = d->interpreterinfos.begin(); it != d->interpreterinfos.end(); ++it)
    {
        if (!it.value())
            continue;
        for (const QString& wildcard : it.value()->wildcard().split(' ', Qt::SkipEmptyParts))
        {
            const QRegularExpression rx = QRegularExpression::fromWildcard(wildcard, Qt::CaseSensitive, QRegularExpression::NonPathWildcardConversion);
            if (rx.match(file).hasMatch())
                return it.value()->interpreterName();
        }
    }
    return QString();
}

Interpreter* Manager::interpreter(const QString& name) const
{
    InterpreterInfo* const info = interpreterInfo(name);
    if (!info)
    {
        qrosswarning(QString("No such interpreter '%1'").arg(name));
        return nullptr;
    }
    const auto interpreter = info->interpreter();
    if (!interpreter)
    {
        qrosswarning(interpreter.error().message);
        return nullptr;
    }
    return *interpreter;
}

QStringList Manager::interpreters() const
{
    return d->interpreters;
}

void Manager::addObject(QObject* object, const QString& name, ObjectOptions options)
{
    d->objects.add(object, name, options);
}

void Manager::removeObject(const QString& name)
{
    d->objects.remove(name);
}

QList<Published> Manager::publishedObjects() const
{
    return d->objects.live();
}

MetaTypeHandler* Manager::metaTypeHandler(const QByteArray& typeName) const
{
    return d->wrappers.value(typeName);
}

void Manager::registerMetaTypeHandler(const QByteArray& typeName, MetaTypeHandler::FunctionPtr* handler)
{
    registerMetaTypeHandler(typeName, new MetaTypeHandler(handler));
}

void Manager::registerMetaTypeHandler(const QByteArray& typeName, MetaTypeHandler::FunctionPtr2* handler)
{
    registerMetaTypeHandler(typeName, new MetaTypeHandler(handler));
}

void Manager::registerMetaTypeHandler(const QByteArray& typeName, MetaTypeHandler* handler)
{
    if (!handler)
    {
        delete d->wrappers.take(typeName);
        return;
    }
    MetaTypeHandler*& registered = d->wrappers[typeName];
    if (registered != handler)
        delete std::exchange(registered, handler);
}

bool Manager::hasHandlerAssigned(const QByteArray& typeName) const
{
    return d->wrappers.contains(typeName);
}
