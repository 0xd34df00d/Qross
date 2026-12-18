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
     * Everything a script makes this way goes with \p engine, which is at
     * the next run of the script at the latest: also what it made for a
     * parent in the application, where it would otherwise pile up run by
     * run. What has no parent belongs to the engine like any such object
     * a slot returns, and goes as soon as the script lets go of it.
     */
    void installWidgets(QQmlEngine& engine, const QString& directory);

    /**
     * Takes the widgets a script made out of the application and leaves
     * them to the event loop to delete. To be called before \p engine
     * goes: an engine deletes at once what it owns as it goes, and the
     * widget may be in the middle of the signal that ends the engine, a
     * button of the script that makes the application run it again.
     * Which widgets the engine still sees as its own by then differs
     * between versions of Qt: since 6.11 it goes after its child objects.
     *
     * A widget that leaves can call a handler of the script, a dock
     * that says it is hidden now. From then on the constructors and
     * loadUi() throw: what they made would stay behind.
     */
    void removeWidgets(QQmlEngine& engine);
}
