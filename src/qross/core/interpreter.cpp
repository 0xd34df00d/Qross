/***************************************************************************
 * interpreter.cpp
 * This file is part of the KDE project
 * copyright (C)2004-2006 by Sebastian Sauer (mail@dipe.org)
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

#include "interpreter.h"
#include "context.h"
#include "script.h"
#include "manager.h"

#include <mutex>
#include <QtCore/QLibrary>

extern "C" {
typedef void* (*def_interpreter_func)(int version, Qross::InterpreterInfo*);
}

using namespace Qross;

namespace
{
    std::expected<Interpreter*, Error> load(InterpreterInfo* info, const QString& file)
    {
        const QString name = info->interpreterName();
        qrossdebug(QString("Loading the interpreter library for %1").arg(name));

        QLibrary library(file);
        library.setLoadHints(QLibrary::ExportExternalSymbolsHint);
        if (!library.load())
            return std::unexpected(Error { QStringLiteral("The plugin of interpreter \"%1\" does not load: %2").arg(name, library.errorString()) });
        const auto entry = reinterpret_cast<def_interpreter_func>(library.resolve("qrossinterpreter"));
        if (!entry)
            return std::unexpected(Error { QStringLiteral("The plugin of interpreter \"%1\", %2, has no entry function").arg(name, file) });
        auto* const interpreter = static_cast<Interpreter*>(entry(QROSS_VERSION, info));
        if (!interpreter)
            return std::unexpected(Error { QStringLiteral("The plugin of interpreter \"%1\", %2, is built for another version of Qross").arg(name, file) });
        return interpreter;
    }
}

/*************************************************************************
 * InterpreterInfo
 */

namespace Qross
{

    /// \internal d-pointer class.
    class InterpreterInfo::Private
    {
    public:
        /// The \a Manager the interpreter serves.
        Manager* manager;
        /// The name the interpreter has. Could be something like "python" or "kjs".
        QString interpretername;
        /// The file of the plugin.
        QString library;
        /// The file wildcard used to determinate extensions.
        QString wildcard;
        /// List of mimetypes this interpreter supports.
        QStringList mimetypes;
        /// The options with their defaults.
        QVariantMap options;
        /// Lets the plugin be loaded once, whichever threads ask.
        std::once_flag loading;
        /// The \a Interpreter instance, null until the plugin is loaded, or why it did not load.
        std::expected<Interpreter*, Error> interpreter = nullptr;
    };

}

InterpreterInfo::InterpreterInfo(Manager* manager, const QString& interpretername, const QString& library, const QString& wildcard, const QStringList& mimetypes, const QVariantMap& options)
    : d(new Private())
{
    d->manager = manager;
    d->interpretername = interpretername;
    d->library = library;
    d->wildcard = wildcard;
    d->mimetypes = mimetypes;
    d->options = options;
}

InterpreterInfo::~InterpreterInfo()
{
    delete d->interpreter.value_or(nullptr);
    delete d;
}

Manager* InterpreterInfo::manager() const
{
    return d->manager;
}

const QString InterpreterInfo::interpreterName() const
{
    return d->interpretername;
}

const QString InterpreterInfo::wildcard() const
{
    return d->wildcard;
}

const QStringList InterpreterInfo::mimeTypes() const
{
    return d->mimetypes;
}

bool InterpreterInfo::hasOption(const QString& name) const
{
    return d->options.contains(name);
}

QVariantMap InterpreterInfo::options() const
{
    return d->options;
}

const QVariant InterpreterInfo::optionValue(const QString& name, const QVariant& defaultvalue) const
{
    return d->options.value(name, defaultvalue);
}

bool InterpreterInfo::setOption(const QString& name, const QVariant& value)
{
    const auto option = d->options.find(name);
    if (option == d->options.end())
        return false;
    *option = value;
    return true;
}

std::expected<Interpreter*, Error> InterpreterInfo::interpreter()
{
    std::call_once(d->loading, [this] { d->interpreter = load(this, d->library); });
    return d->interpreter;
}

/*************************************************************************
 * Interpreter
 */

namespace Qross
{

    /// \internal d-pointer class.
    class Interpreter::Private
    {
    public:
        InterpreterInfo* interpreterinfo;
        Private(InterpreterInfo* info)
            : interpreterinfo(info)
        {
        }
    };

}

Interpreter::Interpreter(InterpreterInfo* info)
    : QObject()
    , d(new Private(info))
{
}

Interpreter::~Interpreter()
{
    delete d;
}

InterpreterInfo* Interpreter::interpreterInfo() const
{
    return d->interpreterinfo;
}
