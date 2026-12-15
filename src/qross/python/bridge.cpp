/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "bridge.h"
#include <cstring>
#include <limits>
#include <QtCore/QCoreApplication>
#include <QtCore/QHash>
#include <QtCore/QSet>
#include "../core/qrossconfig.h"
#include "gil.h"
#include "handle.h"
#include "ref.h"
#include "wrapper.h"

using namespace Qross;

namespace
{
    /// One of the Qt bindings, as far as a script has loaded it.
    struct Binding
    {
        const char* package;
        const char* core;
        /// The module with the functions that go between objects and addresses.
        const char* helper;
        /// The class every object of the binding is an instance of.
        const char* base;
        const char* wrap;
        const char* unwrap;
        /// Tells whether the C++ side of an object is still there, or whether it is gone.
        const char* probe;
        bool probeSaysAlive;
        /// Marks an object as one whose C++ side is gone, where the binding does not find that out by itself.
        const char* invalidate;

        /// Whether the binding runs on the Qt of the application, known once it has loaded QtCore.
        std::optional<bool> shared = {};
        /// The classes found for the names of C++ types, each with a reference of its own.
        QHash<QByteArray, PyObject*> classes = {};
        /// The names no class was found for while \a modules modules were loaded.
        QSet<QByteArray> missing = {};
        Py_ssize_t modules = 0;
        /// What cast() made of each object, with a reference of its own for as long as the object lives.
        QHash<QObject*, PyObject*> casts = {};
    };

    Binding bindings[] = {
        { .package = "PySide6", .core = "PySide6.QtCore", .helper = "shiboken6", .base = "Object", .wrap = "wrapInstance", .unwrap = "getCppPointer", .probe = "isValid", .probeSaysAlive = true, .invalidate = "invalidate" },
        { .package = "PyQt6", .core = "PyQt6.QtCore", .helper = "PyQt6.sip", .base = "simplewrapper", .wrap = "wrapinstance", .unwrap = "unwrapinstance", .probe = "isdeleted", .probeSaysAlive = false, .invalidate = nullptr },
    };

    /// \return the module \p name if something has imported it, borrowed. Nothing here imports a binding itself.
    PyObject* loaded(const char* name)
    {
        return PyDict_GetItemString(PyImport_GetModuleDict(), name);
    }

    /// \return the name of the class of \p object as scripts write it; the two bindings differ in what else they call their classes.
    QByteArray classNameOf(PyObject* object)
    {
        const Ref name(PyType_GetName(Py_TYPE(object)));
        const char* const utf8 = name ? PyUnicode_AsUTF8(name.get()) : nullptr;
        if (!utf8)
            PyErr_Clear();
        return utf8;
    }

    /// \return the address of the C++ side of \p object, or null with the exception raised.
    void* addressOf(const Binding& binding, PyObject* helper, PyObject* object)
    {
        Ref address(PyObject_CallMethod(helper, binding.unwrap, "O", object));
        // shiboken6 answers with an address for every C++ base class.
        if (address && PyTuple_Check(address.get()))
            address = PyTuple_GET_SIZE(address.get()) > 0 ? Ref::borrowed(PyTuple_GET_ITEM(address.get(), 0)) : Ref();
        void* const pointer = address ? PyLong_AsVoidPtr(address.get()) : nullptr;
        if (!pointer && !PyErr_Occurred())
            PyErr_Format(PyExc_RuntimeError, "this %s has no C++ object", classNameOf(object).constData());
        return pointer;
    }

    /// \return whether \p binding and the application see the same application object, which only one Qt gives them.
    bool sharesQt(const Binding& binding, PyObject* helper, PyObject* core)
    {
        const Ref application(PyObject_GetAttrString(core, "QCoreApplication"));
        const Ref instance(application ? PyObject_CallMethod(application.get(), "instance", nullptr) : nullptr);
        if (!instance)
        {
            PyErr_Clear();
            return false;
        }
        if (instance.get() == Py_None)
            return !QCoreApplication::instance();
        void* const address = addressOf(binding, helper, instance.get());
        if (!address)
            PyErr_Clear();
        return address && address == QCoreApplication::instance();
    }

    /// \return the helper module of \p binding once a script has loaded the binding and it shares the Qt of the application, borrowed.
    PyObject* helperOf(Binding& binding)
    {
        PyObject* const helper = loaded(binding.helper);
        if (!helper || binding.shared == false)
            return nullptr;
        if (!binding.shared)
        {
            PyObject* const core = loaded(binding.core);
            if (!core)
                return nullptr;
            binding.shared = sharesQt(binding, helper, core);
            if (!*binding.shared)
                qrosswarning(QStringLiteral("%1 does not run on the Qt of the application; its objects are not passed on").arg(QLatin1String(binding.package)));
        }
        return *binding.shared ? helper : nullptr;
    }

    /// \return whether the module named \p name is one of the package of \p binding.
    bool isModuleOf(const Binding& binding, const char* name)
    {
        const size_t length = std::strlen(binding.package);
        return name && std::strncmp(name, binding.package, length) == 0 && name[length] == '.';
    }

    /// \return whether the class \p type comes with \p binding rather than from a script.
    bool belongsTo(const Binding& binding, PyObject* type)
    {
        const Ref module(PyObject_GetAttrString(type, "__module__"));
        const char* const name = module && PyUnicode_Check(module.get()) ? PyUnicode_AsUTF8(module.get()) : nullptr;
        if (!name)
            PyErr_Clear();
        return isModuleOf(binding, name);
    }

    /// \return the C++ name of \p type, a class of a binding: its qualified name, with the scopes spelled as C++ does.
    QByteArray cppNameOf(PyObject* type)
    {
        const Ref name(PyObject_GetAttrString(type, "__qualname__"));
        const char* const utf8 = name && PyUnicode_Check(name.get()) ? PyUnicode_AsUTF8(name.get()) : nullptr;
        if (!utf8)
        {
            PyErr_Clear();
            return {};
        }
        return QByteArray(utf8).replace('.', "::");
    }

    /// \return the nearest class of \p binding among the class of \p object and its bases, borrowed, or null. A script may have derived from it.
    PyObject* classOf(const Binding& binding, PyObject* object)
    {
        PyObject* const bases = Py_TYPE(object)->tp_mro;
        for (Py_ssize_t i = 0; bases && i < PyTuple_GET_SIZE(bases); ++i)
            if (belongsTo(binding, PyTuple_GET_ITEM(bases, i)))
                return PyTuple_GET_ITEM(bases, i);
        return nullptr;
    }

    /// \return whether \p object is an instance of the class \p name of the module \p module, where that is loaded.
    bool isInstance(PyObject* object, PyObject* module, const char* name)
    {
        const Ref type(module ? PyObject_GetAttrString(module, name) : nullptr);
        const int is = type ? PyObject_IsInstance(object, type.get()) : -1;
        if (is < 0)
            PyErr_Clear();
        return is == 1;
    }

    /**
     * \return the number of \p object if it is an enum member of \p binding,
     * as a value of its C++ type where the metatype system knows that by
     * name; an invalid QVariant if it is none; nothing, with the exception
     * raised, if its value cannot be had. The members of flag types are
     * integers already.
     */
    std::optional<QVariant> enumMember(const Binding& binding, PyObject* object)
    {
        PyObject* const type = reinterpret_cast<PyObject*>(Py_TYPE(object));
        if (!isInstance(object, loaded("enum"), "Enum") || !belongsTo(binding, type))
            return QVariant();
        const Ref value(PyObject_GetAttrString(object, "value"));
        if (!value)
            return std::nullopt;
        if (!PyLong_Check(value.get()))
            return QVariant();
        const long long number = PyLong_AsLongLong(value.get());
        if (number == -1 && PyErr_Occurred())
            return std::nullopt;
        const QVariant plain = number >= std::numeric_limits<int>::min() && number <= std::numeric_limits<int>::max() ? QVariant(int(number)) : QVariant(qlonglong(number));
        const QMetaType known = QMetaType::fromName(cppNameOf(type));
        if (QVariant typed = plain; known.isValid() && (known.flags() & QMetaType::IsEnumeration) && typed.convert(known))
            return typed;
        return plain;
    }

    /// \return a new reference to an instance of \p type that owns a copy of the value at \p data, or null with the exception raised.
    PyObject* copyOf(const Binding& binding, PyObject* helper, PyObject* type, const void* data)
    {
        // A view of the value where it lies, for the copy constructor of the class to read.
        const Ref view(PyObject_CallMethod(helper, binding.wrap, "NO", PyLong_FromVoidPtr(const_cast<void*>(data)), type));
        if (!view)
            return nullptr;
        return PyObject_CallOneArg(type, view.get());
    }

    /// \return the class of \p binding for the C++ type \p name among the modules of the binding loaded so far, borrowed, or null.
    PyObject* classNamed(Binding& binding, PyObject* helper, const QByteArray& name)
    {
        if (PyObject* const known = binding.classes.value(name))
            return known;
        // A module loaded later may bring the class, so a name stays missing only until then.
        const Py_ssize_t modules = PyDict_Size(PyImport_GetModuleDict());
        if (std::exchange(binding.modules, modules) != modules)
            binding.missing.clear();
        if (binding.missing.contains(name))
            return nullptr;
        binding.missing.insert(name);
        // Templates and pointers have no class of their own.
        if (name.contains('<') || name.contains('*') || name.contains(' '))
            return nullptr;

        PyObject* const package = loaded(binding.package);
        const Ref base(PyObject_GetAttrString(helper, binding.base));
        // Looking a class up can load it, which changes the dictionary of the package.
        const Ref members(package && base ? PyDict_Values(PyModule_GetDict(package)) : nullptr);
        if (!members)
        {
            PyErr_Clear();
            return nullptr;
        }
        const QList<QByteArray> scopes = QByteArray(name).replace("::", ".").split('.');
        for (Py_ssize_t i = 0; i < PyList_GET_SIZE(members.get()); ++i)
        {
            PyObject* const module = PyList_GET_ITEM(members.get(), i);
            const char* const moduleName = PyModule_Check(module) ? PyModule_GetName(module) : nullptr;
            if (!moduleName)
                PyErr_Clear();
            if (!isModuleOf(binding, moduleName))
                continue;
            Ref found = Ref::borrowed(module);
            for (const QByteArray& scope : scopes)
            {
                found = Ref(PyObject_GetAttrString(found.get(), scope.constData()));
                if (!found)
                    break;
            }
            if (!found || !PyType_Check(found.get()) || PyObject_IsSubclass(found.get(), base.get()) != 1)
            {
                PyErr_Clear();
                continue;
            }
            binding.missing.remove(name);
            return *binding.classes.insert(name, found.release());
        }
        return nullptr;
    }

    /**
     * Keeps \p view, what a cast made of \p object, until C++ deletes the
     * object, for two things the bindings leave open:
     *
     * - A handler that a script connects through \p view often is all that
     *   still refers to \p view. PyQt6 lets the collector take the two then,
     *   and once that left the handler connected and emptied, so that the
     *   next signal ended the process. Referred to from here, they stay.
     * - PySide6 does not find out that C++ deleted the object, and a script
     *   that went on using \p view would read freed memory. It is told.
     */
    void keep(Binding& binding, QObject* object, PyObject* view)
    {
        if (const auto known = binding.casts.find(object); known != binding.casts.end())
        {
            Py_INCREF(view);
            Py_DECREF(std::exchange(*known, view));
            return;
        }
        Py_INCREF(view);
        binding.casts.insert(object, view);
        QObject::connect(object, &QObject::destroyed, [&binding](QObject* gone) {
            // Python outlives the Manager once a binding is loaded, and this has its work until Python itself is gone.
            if (!Py_IsInitialized())
                return;
            const Gil gil;
            // Whoever deletes the object may be in the middle of raising something.
            const Ref raised(PyErr_GetRaisedException());
            const Ref view(binding.casts.take(gone));
            PyObject* const helper = loaded(binding.helper);
            if (binding.invalidate && helper && view)
                const Ref done(PyObject_CallMethod(helper, binding.invalidate, "O", view.get()));
            PyErr_Clear();
            if (raised)
                PyErr_SetRaisedException(Ref(raised).release());
        });
    }

    /// \return the loaded binding that \p type is a class of, or null.
    Binding* bindingOf(PyObject* type)
    {
        for (Binding& binding : bindings)
        {
            PyObject* const helper = helperOf(binding);
            const Ref base(helper ? PyObject_GetAttrString(helper, binding.base) : nullptr);
            const int derived = base ? PyObject_IsSubclass(type, base.get()) : -1;
            if (derived < 0)
                PyErr_Clear();
            if (derived == 1 && belongsTo(binding, type))
                return &binding;
        }
        return nullptr;
    }
}

std::optional<QVariant> Qross::fromBinding(PyObject* object, QMetaType wanted)
{
    // What a binding hands out is an instance of a class of its own, never a number, a string or a container.
    constexpr unsigned long builtIn = Py_TPFLAGS_LONG_SUBCLASS | Py_TPFLAGS_LIST_SUBCLASS | Py_TPFLAGS_TUPLE_SUBCLASS | Py_TPFLAGS_BYTES_SUBCLASS | Py_TPFLAGS_UNICODE_SUBCLASS | Py_TPFLAGS_DICT_SUBCLASS | Py_TPFLAGS_BASE_EXC_SUBCLASS | Py_TPFLAGS_TYPE_SUBCLASS;
    if (PyType_HasFeature(Py_TYPE(object), builtIn))
        return QVariant();

    for (Binding& binding : bindings)
    {
        PyObject* const helper = helperOf(binding);
        if (!helper)
            continue;
        const std::optional<QVariant> member = enumMember(binding, object);
        if (!member || member->isValid())
            return member;
        if (!isInstance(object, helper, binding.base))
            continue;

        const Ref probed(PyObject_CallMethod(helper, binding.probe, "O", object));
        if (!probed)
            return std::nullopt;
        if ((PyObject_IsTrue(probed.get()) == 1) != binding.probeSaysAlive)
        {
            PyErr_Format(PyExc_RuntimeError, "the C++ object of this %s has been deleted", classNameOf(object).constData());
            return std::nullopt;
        }
        void* const address = addressOf(binding, helper, object);
        if (!address)
            return std::nullopt;
        if (isInstance(object, loaded(binding.core), "QObject"))
            return QVariant::fromValue(static_cast<QObject*>(address));

        PyObject* const type = classOf(binding, object);
        const QByteArray name = type ? cppNameOf(type) : QByteArray();
        // A parameter can also ask for a pointer to the object, which stays with the script.
        if (wanted.isValid() && (wanted.flags() & QMetaType::IsPointer) && name + '*' == wanted.name())
            return QVariant(wanted, &address);
        const QMetaType known = wanted.isValid() && name == wanted.name() ? wanted : QMetaType::fromName(name);
        if (!known.isValid() || (known.flags() & QMetaType::IsPointer) || !known.isCopyConstructible())
            return QVariant();
        return QVariant(known, address);
    }
    return QVariant();
}

PyObject* Qross::toBinding(const QVariant& value)
{
    const QMetaType type = value.metaType();
    if (!type.isValid() || (type.flags() & (QMetaType::IsPointer | QMetaType::IsEnumeration)))
        return nullptr;
    const QByteArray name = type.name();
    for (Binding& binding : bindings)
    {
        PyObject* const helper = helperOf(binding);
        PyObject* const found = helper ? classNamed(binding, helper, name) : nullptr;
        if (!found)
            continue;
        if (PyObject* const copy = copyOf(binding, helper, found, value.constData()))
            return copy;
        // A class without a copy constructor leaves the value to the next binding, or to a handle.
        PyErr_Clear();
    }
    return nullptr;
}

PyObject* Qross::castToBinding(PyObject*, PyObject* args)
{
    PyObject* object = nullptr;
    PyObject* type = nullptr;
    if (!PyArg_ParseTuple(args, "OO:cast", &object, &type))
        return nullptr;
    Binding* const binding = PyType_Check(type) ? bindingOf(type) : nullptr;
    if (!binding)
    {
        PyErr_SetString(PyExc_TypeError, "cast() expects a class of PySide6 or PyQt6, once a script has imported it");
        return nullptr;
    }
    const int is = PyObject_IsInstance(object, type);
    if (is != 0)
        return is < 0 ? nullptr : Py_NewRef(object);

    PyObject* const helper = helperOf(*binding);
    const QByteArray name = cppNameOf(type);
    if (isWrapper(object))
    {
        QObject* const wrapped = unwrapObject(object);
        if (!wrapped)
        {
            PyErr_SetString(PyExc_RuntimeError, "the wrapped QObject has been deleted");
            return nullptr;
        }
        if (!wrapped->inherits(name.constData()))
        {
            PyErr_Format(PyExc_TypeError, "a %s is no %s", wrapped->metaObject()->className(), name.constData());
            return nullptr;
        }
        // PySide6 makes an instance of the class it is given and keeps it for the object, so that the class asked for
        // first would decide what every later cast gets. The class of the object itself, or the nearest one the
        // binding has, serves them all, and is what PyQt6 arrives at by itself.
        PyObject* nearest = type;
        for (const QMetaObject* meta = wrapped->metaObject(); meta && nearest == type; meta = meta->superClass())
            if (PyObject* const found = classNamed(*binding, helper, meta->className()); found && PyObject_IsSubclass(found, type) == 1)
                nearest = found;
        PyErr_Clear();
        PyObject* const view = PyObject_CallMethod(helper, binding->wrap, "NO", PyLong_FromVoidPtr(wrapped), nearest);
        if (view)
            keep(*binding, wrapped, view);
        return view;
    }
    if (const QVariant* const held = unwrapValue(object))
    {
        if (name != held->typeName())
        {
            PyErr_Format(PyExc_TypeError, "a %s is no %s", held->typeName(), name.constData());
            return nullptr;
        }
        return copyOf(*binding, helper, type, held->constData());
    }
    PyErr_Format(PyExc_TypeError, "cast() expects an object or a value that Qross handed out, not %s", Py_TYPE(object)->tp_name);
    return nullptr;
}

bool Qross::bindingsLoaded()
{
    for (const Binding& binding : bindings)
        if (loaded(binding.helper))
            return true;
    return false;
}

void Qross::forgetBindings()
{
    for (Binding& binding : bindings)
    {
        for (PyObject* const type : std::as_const(binding.classes))
            Py_DECREF(type);
        for (PyObject* const view : std::as_const(binding.casts))
            Py_DECREF(view);
        binding.classes.clear();
        binding.casts.clear();
        binding.missing.clear();
        binding.shared.reset();
    }
}
