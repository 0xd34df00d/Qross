/***************************************************************************
 * interpreter.h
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

#pragma once

#include <expected>
#include <memory>
#include <QtCore/QMap>
#include <QtCore/QObject>
#include <QtCore/QStringList>
#include <QtCore/QVariant>
#include "error.h"
#include "qrossconfig.h"

namespace Qross
{

    // Forward declaration.
    class Manager;
    class Script;
    class Context;
    class Interpreter;

    /**
     * The InterpreterInfo class provides abstract information about
     * a \a Interpreter before the interpreter-backend itself is
     * loaded.
     */
    class QROSSCORE_EXPORT InterpreterInfo
    {
    public:
        /**
         * Constructor.
         *
         * \param manager The \a Manager the interpreter serves.
         * \param interpretername The name of the interpreter. The name is
         * used internaly as unique identifier for the interpreter and
         * could be for example "python", "ruby" or "javascript".
         * \param library The file of the plugin that implements the
         * interpreter. It is loaded when interpreter() is first called.
         * The entry function each interpreter-backend does provide
         * looks like this;
         * \code
         * typedef void* (*def_interpreter_func)(int version, Qross::InterpreterInfo*);
         * \endcode
         * The def_interpreter_func function will be used by Qross to
         * create the interpreter. The passed version is used to be able
         * to versioning details and we use the QROSS_VERSION defined within
         * the qrossconfig.h file here.
         * \param wildcard File wildcard that identifies a by the interpreter
         * supported scripting files. As example Python does define here
         * "*.py" while Java does define "*.java *.class".
         * \param mimetypes The file mimetype that identifies a by the interpreter
         * supported scripting files. As example Python does define "text/x-python"
         * here while Ruby defines "application/x-ruby" and Java "application/java".
         * \param options The options the backend declares, with their defaults.
         */
        InterpreterInfo(Manager* manager, const QString& interpretername, const QString& library, const QString& wildcard, const QStringList& mimetypes, const QVariantMap& options = {});

        /**
         * Destructor.
         */
        ~InterpreterInfo();

        /// The \a Manager the interpreter serves.
        Manager* manager() const;

        /**
         * \return the name of the interpreter. For example "python" or "kjs".
         */
        const QString interpreterName() const;

        /**
         * \return the file-wildcard used to determinate by this interpreter
         * used scriptingfiles. Those filter will be used e.g. with
         * KGlobal::dirs()->findAllResources() as filtermask. For example
         * python just defines it as "*py".
         */
        const QString wildcard() const;

        /**
         * List of mimetypes this interpreter supports.
         * \return QStringList with mimetypes like "application/javascript".
         */
        const QStringList mimeTypes() const;

        /// \return whether the backend declares an option \p name.
        bool hasOption(const QString& name) const;

        /// The options the backend declares, with their defaults.
        QVariantMap options() const;

        /**
         * \return the value of the option defined with \p name . If there
         * doesn't exists an option with such a name, the \p defaultvalue
         * is returned.
         */
        const QVariant optionValue(const QString& name, const QVariant& defaultvalue = QVariant()) const;

        /**
         * Sets the option \p name to \p value: for the scripts that do
         * not override it in their \a Config, and for the interpreter
         * itself, which reads an option such as Ruby's \c crashHandlers
         * once, when it starts. To be called before scripts use the
         * interpreter; it does not load the plugin.
         *
         * \return whether the backend declares an option \p name; no
         * other can be set.
         */
        bool setOption(const QString& name, const QVariant& value);

        /**
         * \return the \a Interpreter instance this \a InterpreterInfo
         * is the describer for, or why there is none: its plugin does
         * not load or is built for another version of Qross. The first
         * call loads the plugin; what it finds stays the answer, so a
         * plugin that failed is not tried again. Any thread may call.
         */
        std::expected<Interpreter*, Error> interpreter();
    private:
        /// \internal d-pointer class.
        class Private;
        /// \internal d-pointer instance.
        Private* const d;
    };

    /**
     * Base class for interpreter implementations.
     *
     * Each scripting backend needs to inherit its own
     * interpreter and implement it.
     *
     * The Interpreter will be managed by the \a Manager
     * class and does provide a factory method to create
     * \a Context implementations.
     */
    class QROSSCORE_EXPORT Interpreter : public QObject
    {
        Q_OBJECT
    public:
        /**
         * Constructor.
         *
         * \param info is the \a InterpreterInfo instance
         *        that describes this interpreter.
         */
        explicit Interpreter(InterpreterInfo* info);

        /**
         * Destructor.
         */
        virtual ~Interpreter();

        /**
         * \return the \a InterpreterInfo that represents
         * this \a Interpreter .
         */
        InterpreterInfo* interpreterInfo() const;

        /// A context for \p script, or why this interpreter cannot provide one.
        virtual std::expected<std::unique_ptr<Context>, Error> createContext(Script* script) = 0;
    private:
        /// \internal d-pointer class.
        class Private;
        /// \internal d-pointer instance.
        Private* const d;
    };

}
