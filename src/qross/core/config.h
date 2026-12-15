/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#pragma once

#include <variant>
#include <QtCore/QByteArray>
#include <QtCore/QList>
#include <QtCore/QString>
#include "published.h"

namespace Qross
{
    /// A script file, read again by every run; its directory joins the module path of the language.
    struct File
    {
        QString path;
    };

    /// Script code given directly, with the name that errors and traces show for it.
    struct Code
    {
        QByteArray text;
        QString name = QStringLiteral("<script>");
    };

    /// What a JavaScript script may choose.
    struct JavaScriptOptions
    {
        /**
         * Whether the engine imports the QtQml module first, which gives
         * QModelIndex and its relatives members such as \c row, \c column
         * and \c data(). The import registers those types for the whole
         * process, so switching this off only spares the import once any
         * script has done it.
         */
        bool qml = true;

        /**
         * Whether the script can make widgets: the engine then has a
         * constructor for every widget class QUiLoader has built in and for
         * the common layouts, as in \c new \c QPushButton(parent), and the
         * functions \c loadUi(file, parent) and \c findChild(object, name).
         * What the script makes goes with its next run or its end, wherever
         * in the application it was put. The script fails unless the backend
         * is built with widgets, the application is a QApplication and the
         * script runs on its thread.
         */
        bool widgets = false;
    };

    /**
     * What a \a Script may choose, with a member for each language that
     * offers a choice. A script reads the member of its own language, so
     * one value serves whatever language a script turns out to be in.
     */
    struct Options
    {
        JavaScriptOptions javascript = {};
    };

    /// Everything a \a Script is made of.
    struct Config
    {
        std::variant<File, Code> source;
        /// Empty means the interpreter that claims the extension of the file.
        QString interpreter = {};
        Options options = {};
        QList<Published> objects = {};
    };
}
