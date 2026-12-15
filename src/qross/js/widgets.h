/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#pragma once

#include <optional>
#include <QtCore/QString>
#include "../core/error.h"

class QQmlEngine;

namespace Qross
{
    /**
     * \return why a script cannot have the \c widgets option of
     * \a JavaScriptOptions here, if it cannot: the backend is built without
     * widgets, the application is no QApplication, or this is not its
     * thread.
     */
    std::optional<Error> widgetsRefusal();

    /**
     * Gives \p engine what the \c widgets option promises a script:
     *
     * - a constructor for every widget class QUiLoader has built in, such
     *   as \c QPushButton(parent), called with \c new or without. A widget
     *   made for a parent that has a layout takes its place in that layout.
     * - \c QVBoxLayout(parent), \c QHBoxLayout(parent), \c QGridLayout(parent)
     *   and \c QFormLayout(parent). The parent is the widget they lay out
     *   or a box layout they go into; what they make has addWidget(),
     *   addLayout() and, for a form, addRow().
     * - \c loadUi(file, parent) for a form made with Qt Designer, a
     *   relative \p file being one in \p directory, and
     *   \c findChild(object, name) for the objects inside it.
     *
     * What a script makes without a parent belongs to the engine, as any
     * object without a parent that a slot returns: it goes when the script
     * lets go of it, and with the engine at the latest.
     */
    void installWidgets(QQmlEngine& engine, const QString& directory);
}
