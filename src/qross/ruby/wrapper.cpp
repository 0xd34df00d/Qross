/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * Copyright (C) 2005-2007 Cyrille Berger <cberger@cberger.net>
 * Copyright (C) 2006-2007 Sebastian Sauer <mail@dipe.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "wrapper.h"
#include <limits>
#include <QtCore/QHash>
#include <QtCore/QMetaMethod>
#include <QtCore/QMetaProperty>
#include <QtCore/QPointer>
#include <QtCore/QRect>
#include <QtCore/QSequentialIterable>
#include <QtCore/QSet>
#include <QtCore/QVarLengthArray>
#include "../core/metafunction.h"
#include "../core/number.h"
#include "../core/object.h"
#include "../core/wrapperinterface.h"
#include "call.h"
#include "context.h"
#include "function.h"
#include "object.h"
#include "stack.h"
#include "variant.h"

using namespace Qross;

namespace
{
    void freeWrapper(void* pointer)
    {
        delete static_cast<QPointer<QObject>*>(pointer);
    }

    size_t wrapperSize(const void*)
    {
        return sizeof(QPointer<QObject>);
    }

    const rb_data_type_t wrapperType = {
        .wrap_struct_name = "Qross::QObject",
        .function = { .dmark = nullptr, .dfree = freeWrapper, .dsize = wrapperSize },
        .flags = RUBY_TYPED_FREE_IMMEDIATELY,
    };

    /// What a metaobject offers under which name, computed once per class.
    struct Index
    {
        QHash<QByteArray, QList<int>> methods;
        QHash<QByteArray, int> enums;
    };

    const Index& indexOf(const QMetaObject* meta)
    {
        // Never destroyed: the exit hooks of scripts run when the Manager goes, which is
        // during static destruction for a host that keeps it in a static, and they call methods.
        static auto& cache = *new QHash<const QMetaObject*, Index>;
        const auto found = cache.constFind(meta);
        if (found != cache.cend())
            return found.value();

        Index index;
        for (int i = 0; i < meta->methodCount(); ++i)
        {
            const QMetaMethod method = meta->method(i);
            if (method.access() == QMetaMethod::Private || method.methodType() == QMetaMethod::Constructor)
                continue;
            // Scripts get the signals of QObject but not deleteLater().
            if (method.enclosingMetaObject() == &QObject::staticMetaObject && method.methodType() != QMetaMethod::Signal)
                continue;
            index.methods[method.name()] << i;
        }
        for (int i = 0; i < meta->enumeratorCount(); ++i)
        {
            const QMetaEnum enumerator = meta->enumerator(i);
            for (int j = 0; j < enumerator.keyCount(); ++j)
                index.enums.insert(enumerator.key(j), enumerator.value(j));
        }
        return *cache.insert(meta, index);
    }

    QObject* objectOf(VALUE self)
    {
        const auto* const pointer = static_cast<const QPointer<QObject>*>(RTYPEDDATA_DATA(self));
        return pointer ? pointer->data() : nullptr;
    }

    /// \return the wrapped object, or RuntimeError when it is gone.
    std::expected<QObject*, VALUE> liveObject(VALUE self)
    {
        if (QObject* const object = objectOf(self))
            return object;
        return fail(rb_eRuntimeError, QStringLiteral("the wrapped QObject has been deleted"));
    }

    /// Storage for one slot of a metacall.
    struct Argument
    {
        QVariant value;
        bool variant = false;

        void* data() { return variant ? static_cast<void*>(&value) : value.data(); }
    };

    /// Reads \p count numbers from \p array; \p integral asks for numbers an int holds.
    bool numbers(VALUE array, long count, double* out, bool integral = false)
    {
        if (!RB_TYPE_P(array, T_ARRAY) || RARRAY_LEN(array) != count)
            return false;
        for (long i = 0; i < count; ++i)
        {
            const VALUE item = rb_ary_entry(array, i);
            if (RB_FLOAT_TYPE_P(item))
                out[i] = RFLOAT_VALUE(item);
            else if (FIXNUM_P(item))
                out[i] = double(FIX2LONG(item));
            else if (RB_TYPE_P(item, T_BIGNUM))
                out[i] = rb_big2dbl(item);
            else
                return false;
            // False for a NaN as well.
            if (integral && !(out[i] >= std::numeric_limits<int>::min() && out[i] <= std::numeric_limits<int>::max()))
                return false;
        }
        return true;
    }

    bool convertGeometry(VALUE value, QMetaType type, Argument& argument)
    {
        double n[4] = {};
        switch (type.id())
        {
        case QMetaType::QSize:
            if (numbers(value, 2, n, true))
                argument.value = QSize(int(n[0]), int(n[1]));
            break;
        case QMetaType::QSizeF:
            if (numbers(value, 2, n))
                argument.value = QSizeF(n[0], n[1]);
            break;
        case QMetaType::QPoint:
            if (numbers(value, 2, n, true))
                argument.value = QPoint(int(n[0]), int(n[1]));
            break;
        case QMetaType::QPointF:
            if (numbers(value, 2, n))
                argument.value = QPointF(n[0], n[1]);
            break;
        case QMetaType::QRect:
            if (numbers(value, 4, n, true))
                argument.value = QRect(int(n[0]), int(n[1]), int(n[2]), int(n[3]));
            break;
        case QMetaType::QRectF:
            if (numbers(value, 4, n))
                argument.value = QRectF(n[0], n[1], n[2], n[3]);
            break;
        default:
            break;
        }
        return argument.value.isValid();
    }

    /// Fills \p argument for a parameter or property of \p type, which must be valid, or explains in a TypeError why \p value does not fit.
    std::expected<void, VALUE> convertArgument(VALUE value, QMetaType type, Argument& argument)
    {
        if (type == QMetaType::fromType<QVariant>())
        {
            auto converted = toVariant(value);
            if (!converted)
                return std::unexpected(converted.error());
            argument.value = std::move(*converted);
            argument.variant = true;
            return {};
        }
        if (NIL_P(value))
        {
            argument.value = QVariant(type);
            if (argument.value.isValid())
                return {};
            return fail(rb_eTypeError, QStringLiteral("cannot pass nil as %1").arg(QString::fromLatin1(type.name())));
        }
        if (type == QMetaType::fromType<Object::Ptr>())
        {
            argument.value = QVariant::fromValue(Object::Ptr(new RubyObject(value)));
            return {};
        }
        if (isWrapper(value))
        {
            const auto wrapped = liveObject(value);
            if (!wrapped)
                return std::unexpected(wrapped.error());
            const bool expectsObject = type.flags() & QMetaType::PointerToQObject;
            const QMetaObject* const target = type.metaObject();
            if (expectsObject && (!target || target->cast(*wrapped)))
            {
                argument.value = QVariant(type, &*wrapped);
                return {};
            }
            const auto* const interface = dynamic_cast<const WrapperInterface*>(*wrapped);
            if (!interface || interface->wrappedType() != type)
            {
                const QString given = QString::fromLatin1((*wrapped)->metaObject()->className());
                const QString expected = QString::fromLatin1(type.name());
                return fail(rb_eTypeError, expectsObject ? QStringLiteral("expected %1, got %2").arg(expected, given) : QStringLiteral("cannot pass a %1 as %2").arg(given, expected));
            }
            void* const pointer = interface->wrappedObject();
            argument.value = (type.flags() & QMetaType::IsPointer) ? QVariant(type, &pointer) : QVariant(type, pointer);
            return {};
        }
        if (const QVariant* const held = unwrapValue(value))
        {
            argument.value = *held;
            if (held->metaType() == type || argument.value.convert(type))
                return {};
            return fail(rb_eTypeError, QStringLiteral("cannot pass a %1 as %2").arg(QString::fromLatin1(held->typeName()), QString::fromLatin1(type.name())));
        }
        if (convertGeometry(value, type, argument))
            return {};

        auto converted = toVariant(value);
        if (!converted)
            return std::unexpected(converted.error());
        if (!fitsNumber(*converted, type))
            return fail(rb_eRangeError, QStringLiteral("number beyond the range of %1").arg(QString::fromLatin1(type.name())));
        if (converted->metaType() == type || converted->convert(type))
        {
            argument.value = std::move(*converted);
            return {};
        }

        // Any other array fills a container through the metatype's view.
        argument.value = QVariant(type);
        QSequentialIterable sequence;
        if (RB_TYPE_P(value, T_ARRAY) && argument.value.isValid() && QMetaType::view(type, argument.value.data(), QMetaType::fromType<QSequentialIterable>(), &sequence))
        {
            for (long i = 0; i < RARRAY_LEN(value); ++i)
            {
                Argument element;
                if (const auto ok = convertArgument(rb_ary_entry(value, i), sequence.valueMetaType(), element); !ok)
                    return ok;
                sequence.addValue(element.value, QSequentialIterable::AtEnd);
            }
            return {};
        }

        return fail(rb_eTypeError, QStringLiteral("cannot convert %1 to %2").arg(QString::fromUtf8(rb_obj_classname(value)), QString::fromLatin1(type.name())));
    }

    /**
     * convertArgument() for a value on its way to the object of \p self.
     * Converting can run code of the script, which can delete that object,
     * so this gives back the object as it is afterwards: still there, or a
     * RuntimeError.
     */
    std::expected<QObject*, VALUE> convertFor(VALUE self, VALUE value, QMetaType type, Argument& argument)
    {
        if (const auto ok = convertArgument(value, type, argument); !ok)
            return std::unexpected(ok.error());
        return liveObject(self);
    }

    /// Succeeds when the metatype system knows every parameter type of \p method; otherwise names the one it does not know in a TypeError.
    std::expected<void, VALUE> requireKnownParameters(const QMetaMethod& method)
    {
        for (int i = 0; i < method.parameterCount(); ++i)
            if (!method.parameterMetaType(i).isValid())
                return fail(rb_eTypeError, QStringLiteral("the parameter type %1 of %2() is unknown to the metatype system").arg(QString::fromLatin1(method.parameterTypeName(i)), QString::fromLatin1(method.name())));
        return {};
    }

    /// Calls the method \p name of \p object, which \p self wraps.
    Result callMetaMethod(VALUE self, QObject* object, const QByteArray& name, int argc, const VALUE* argv)
    {
        const QMetaObject* const meta = object->metaObject();

        // The first overload whose arguments convert wins.
        QVarLengthArray<Argument, 8> arguments;
        QMetaMethod chosen;
        VALUE lastError = Qnil;
        for (const int index : indexOf(meta).methods.value(name))
        {
            const QMetaMethod candidate = meta->method(index);
            if (candidate.parameterCount() != argc)
                continue;
            arguments.clear();
            arguments.resize(argc);
            std::expected<void, VALUE> converted = requireKnownParameters(candidate);
            for (int i = 0; i < argc && converted; ++i)
                converted = convertArgument(argv[i], candidate.parameterMetaType(i), arguments[i]);
            // Converting an argument can run code of the script, which can delete the object.
            if (const auto alive = liveObject(self); !alive)
                return std::unexpected(alive.error());
            if (converted)
            {
                chosen = candidate;
                break;
            }
            lastError = converted.error();
        }
        if (!chosen.isValid())
        {
            if (!NIL_P(lastError))
                return std::unexpected(lastError);
            return fail(rb_eArgError, QStringLiteral("wrong number of arguments for %1.%2 (given %3)").arg(QString::fromLatin1(meta->className()), QString::fromLatin1(name)).arg(argc));
        }

        const QMetaType returnType = chosen.returnMetaType();
        if (!returnType.isValid())
            return fail(rb_eTypeError, QStringLiteral("the return type %1 of %2() is unknown to the metatype system").arg(QString::fromLatin1(chosen.typeName()), QString::fromLatin1(name)));
        const bool hasResult = returnType.id() != QMetaType::Void;
        Argument result;
        if (hasResult)
        {
            if (returnType == QMetaType::fromType<QVariant>())
                result.variant = true;
            else
                result.value = QVariant(returnType);
            if (!result.variant && !result.value.isValid())
                return fail(rb_eTypeError, QStringLiteral("cannot hold a return value of type %1").arg(QString::fromLatin1(returnType.name())));
        }

        QVarLengthArray<void*, 9> pointers(argc + 1);
        pointers[0] = hasResult ? result.data() : nullptr;
        for (int i = 0; i < argc; ++i)
            pointers[i + 1] = arguments[i].data();
        QMetaObject::metacall(object, QMetaObject::InvokeMetaMethod, chosen.methodIndex(), pointers.data());

        if (!hasResult)
            return Qnil;
        return toRuby(result.value);
    }

    Result readProperty(QObject* object, const QMetaProperty& property)
    {
        if (!property.isReadable())
            return fail(rb_eNoMethodError, QStringLiteral("property %1 is not readable").arg(QString::fromLatin1(property.name())));
        return toRuby(property.read(object));
    }

    Result writeProperty(VALUE self, const QMetaProperty& property, VALUE value)
    {
        if (!property.isWritable())
            return fail(rb_eNoMethodError, QStringLiteral("property %1 is not writable").arg(QString::fromLatin1(property.name())));
        Argument argument;
        const auto object = convertFor(self, value, property.metaType(), argument);
        if (!object)
            return std::unexpected(object.error());
        if (!property.write(*object, argument.value))
            return fail(rb_eRuntimeError, QStringLiteral("setting %1 failed").arg(QString::fromLatin1(property.name())));
        return value;
    }

    /**
     * The body of every generated method. Property accessors, Qt methods
     * and enum keys are told apart by the name Ruby called.
     */
    Result dispatchImpl(int argc, VALUE* argv, VALUE self)
    {
        const auto object = liveObject(self);
        if (!object)
            return std::unexpected(object.error());
        const QByteArray name = rb_id2name(rb_frame_this_func());
        if (name.isEmpty())
            return fail(rb_eRuntimeError, QStringLiteral("cannot tell which method was called"));
        const QMetaObject* const meta = (*object)->metaObject();

        if (name.endsWith('='))
        {
            const int index = meta->indexOfProperty(name.chopped(1).constData());
            if (index >= 0 && argc == 1)
                return writeProperty(self, meta->property(index), argv[0]);
        }
        else if (argc == 0)
        {
            const int index = meta->indexOfProperty(name.constData());
            if (index >= 0)
                return readProperty(*object, meta->property(index));
        }

        const Index& index = indexOf(meta);
        if (index.methods.contains(name))
            return callMetaMethod(self, *object, name, argc, argv);
        if (const auto found = index.enums.constFind(name); found != index.enums.cend() && argc == 0)
            return INT2NUM(found.value());
        return fail(rb_eArgError, QStringLiteral("wrong number of arguments for %1.%2 (given %3)").arg(QString::fromLatin1(meta->className()), QString::fromLatin1(name)).arg(argc));
    }

    Result propertyImpl(VALUE self, VALUE name)
    {
        const auto object = liveObject(self);
        if (!object)
            return std::unexpected(object.error());
        return toRuby((*object)->property(toString(name).toUtf8().constData()));
    }

    Result setPropertyImpl(VALUE self, VALUE name, VALUE value)
    {
        const auto object = liveObject(self);
        if (!object)
            return std::unexpected(object.error());
        const QByteArray utf8 = toString(name).toUtf8();
        const QMetaObject* const meta = (*object)->metaObject();
        const int index = meta->indexOfProperty(utf8.constData());
        Argument argument;
        const auto target = convertFor(self, value, index >= 0 ? meta->property(index).metaType() : QMetaType::fromType<QVariant>(), argument);
        if (!target)
            return std::unexpected(target.error());
        (*target)->setProperty(utf8.constData(), argument.value);
        return Qnil;
    }

    Result classNameImpl(VALUE self)
    {
        const auto object = liveObject(self);
        if (!object)
            return std::unexpected(object.error());
        return fromString(QString::fromLatin1((*object)->metaObject()->className()));
    }

    Result childrenImpl(VALUE self)
    {
        const auto object = liveObject(self);
        if (!object)
            return std::unexpected(object.error());
        const VALUE children = rb_ary_new();
        for (QObject* const child : (*object)->children())
        {
            // The relays of the connections scripts made can be children of the sender, and are not for scripts to see.
            if (!dynamic_cast<MetaFunction*>(child))
                rb_ary_push(children, wrapObject(child));
        }
        return children;
    }

    /// \return the signal \p spec names: a signature picks one overload, a bare name takes the first.
    QMetaMethod findSignal(const QMetaObject* meta, const QByteArray& spec)
    {
        if (spec.contains('('))
        {
            const int index = meta->indexOfSignal(QMetaObject::normalizedSignature(spec.constData()));
            return index >= 0 ? meta->method(index) : QMetaMethod();
        }
        for (const int index : indexOf(meta).methods.value(spec))
            if (meta->method(index).methodType() == QMetaMethod::Signal)
                return meta->method(index);
        return {};
    }

    Result connectImpl(int argc, VALUE* argv, VALUE self)
    {
        if (argc < 1 || argc > 2)
            return fail(rb_eArgError, QStringLiteral("wrong number of arguments (given %1, expected 1..2)").arg(argc));
        const VALUE callable = argc == 2 ? argv[1] : rb_block_given_p() ? rb_block_proc() :
                                                                          Qnil;
        if (NIL_P(callable) || !rb_respond_to(callable, rb_intern("call")))
            return fail(rb_eArgError, QStringLiteral("connect() expects a block or something that responds to call"));
        // Only now: a script can define respond_to? and delete the object from there.
        const auto object = liveObject(self);
        if (!object)
            return std::unexpected(object.error());

        const QByteArray spec = toString(argv[0]).toUtf8();
        const QMetaMethod signal = findSignal((*object)->metaObject(), spec);
        if (!signal.isValid())
            return fail(rb_eArgError, QStringLiteral("%1 has no signal %2").arg(QString::fromLatin1((*object)->metaObject()->className()), QString::fromUtf8(spec)));
        new RubyFunction(*object, signal, callable, RubyContext::current());
        return callable;
    }

    Result disconnectImpl(int argc, VALUE* argv, VALUE self)
    {
        if (argc < 1 || argc > 2)
            return fail(rb_eArgError, QStringLiteral("wrong number of arguments (given %1, expected 1..2)").arg(argc));
        const auto object = liveObject(self);
        if (!object)
            return std::unexpected(object.error());

        const QByteArray spec = toString(argv[0]).toUtf8();
        const QMetaMethod signal = findSignal((*object)->metaObject(), spec);
        if (!signal.isValid())
            return fail(rb_eArgError, QStringLiteral("%1 has no signal %2").arg(QString::fromLatin1((*object)->metaObject()->className()), QString::fromUtf8(spec)));
        const VALUE callable = argc == 2 ? argv[1] : Qnil;
        const bool exact = spec.contains('(');
        const QByteArray name = signal.name();
        // The comparison runs code of the script, which can drop any of the relays.
        for (const QPointer<RubyFunction>& relay : RubyFunction::relaysOf(*object))
        {
            if (!relay)
                continue;
            const bool sameSignal = exact ? relay->signal() == signal : relay->signal().name() == name;
            if (sameSignal && (NIL_P(callable) || relay->matches(callable)) && relay)
                delete relay.data();
        }
        return Qnil;
    }

    Result equalImpl(VALUE self, VALUE other)
    {
        return isWrapper(other) && objectOf(self) == objectOf(other) ? Qtrue : Qfalse;
    }

    Result hashImpl(VALUE self)
    {
        return LONG2NUM(long(reinterpret_cast<quintptr>(objectOf(self)) >> 4));
    }

    Result inspectImpl(VALUE self)
    {
        QObject* const object = objectOf(self);
        const VALUE klass = rb_obj_class(self);
        QString name = toString(rb_mod_name(klass));
        if (name.isEmpty())
            name = QString::fromLatin1(object ? object->metaObject()->className() : "QObject");
        if (!object)
            return fromString(QStringLiteral("#<%1 (deleted)>").arg(name));
        return fromString(QStringLiteral("#<%1:0x%2 \"%3\">").arg(name, QString::number(reinterpret_cast<quintptr>(object), 16), object->objectName()));
    }

    /// Dynamic properties; anything else is left to Ruby, signalled by Qundef.
    Result methodMissingImpl(int argc, VALUE* argv, VALUE self)
    {
        QObject* const object = argc >= 1 ? objectOf(self) : nullptr;
        if (!object)
            return Qundef;
        const QByteArray name = toString(argv[0]).toUtf8();
        const QList<QByteArray> dynamic = object->dynamicPropertyNames();
        if (argc == 1 && dynamic.contains(name))
            return toRuby(object->property(name.constData()));
        if (argc == 2 && name.endsWith('=') && dynamic.contains(name.chopped(1)))
        {
            Argument argument;
            const auto target = convertFor(self, argv[1], QMetaType::fromType<QVariant>(), argument);
            if (!target)
                return std::unexpected(target.error());
            (*target)->setProperty(name.chopped(1).constData(), argument.value);
            return argv[1];
        }
        return Qundef;
    }

    Result stackLevelTooDeep()
    {
        return fail(rb_eSysStackError, QStringLiteral("stack level too deep"));
    }

    VALUE methodMissing(int argc, VALUE* argv, VALUE self)
    {
        const Result result = stackNearlyFull() ? stackLevelTooDeep() : methodMissingImpl(argc, argv, self);
        if (!result)
            rb_exc_raise(result.error());
        if (*result == Qundef)
            return rb_call_super(argc, argv);
        return *result;
    }

    VALUE respondToMissing(VALUE self, VALUE name, VALUE)
    {
        QObject* const object = objectOf(self);
        if (!object)
            return Qfalse;
        const QByteArray utf8 = toString(name).toUtf8();
        const QList<QByteArray> dynamic = object->dynamicPropertyNames();
        return dynamic.contains(utf8) || (utf8.endsWith('=') && dynamic.contains(utf8.chopped(1))) ? Qtrue : Qfalse;
    }

    /**
     * Raises what \p Impl failed with, once nothing of it is left on the
     * stack, and SystemStackError without calling it when the stack is
     * nearly full: every way from Ruby into the application leads through
     * here or through methodMissing().
     */
    template<auto Impl>
    struct Method;

    template<typename... Args, Result (*Impl)(Args...)>
    struct Method<Impl>
    {
        static VALUE call(Args... args)
        {
            const Result result = stackNearlyFull() ? stackLevelTooDeep() : Impl(args...);
            if (!result)
                rb_exc_raise(result.error());
            return *result;
        }
    };

    struct Naming
    {
        VALUE klass;
        const QList<QByteArray>* path;
    };

    /// Runs under rb_protect: a script can replace or freeze ::Qross and what it holds, and then the calls here raise.
    VALUE nameUnderQross(VALUE argument)
    {
        const auto* const naming = reinterpret_cast<const Naming*>(argument);
        VALUE outer = rb_define_module("Qross");
        for (qsizetype i = 0; i < naming->path->size(); ++i)
        {
            const QByteArray& part = naming->path->at(i);
            const ID id = rb_intern2(part.constData(), part.size());
            if (!rb_is_const_id(id))
                return Qnil;
            const bool last = i == naming->path->size() - 1;
            if (rb_const_defined_at(outer, id))
            {
                if (last)
                    return Qnil;
                outer = rb_const_get_at(outer, id);
                if (!RB_TYPE_P(outer, T_MODULE))
                    return Qnil;
            }
            else if (last)
                rb_const_set(outer, id, naming->klass);
            else
                outer = rb_define_module_under(outer, part.constData());
        }
        return Qnil;
    }

    /// Names \p klass after the C++ class under Qross, where the name allows it and is still free.
    void nameClass(VALUE klass, const char* className)
    {
        QStringList parts = QString::fromLatin1(className).split(QStringLiteral("::"));
        if (parts.size() > 1 && parts.first() == QLatin1String("Qross"))
            parts.removeFirst();
        QList<QByteArray> path;
        for (const QString& part : std::as_const(parts))
            path << part.toUtf8();
        const Naming naming { klass, &path };
        // The name is a convenience: a class that cannot have it works without.
        (void)runProtected(nameUnderQross, reinterpret_cast<VALUE>(&naming));
    }

    void defineRoot(VALUE klass)
    {
        rb_undef_alloc_func(klass);
        rb_define_method(klass, "property", Method<propertyImpl>::call, 1);
        rb_define_method(klass, "setProperty", Method<setPropertyImpl>::call, 2);
        rb_define_method(klass, "className", Method<classNameImpl>::call, 0);
        rb_define_method(klass, "children", Method<childrenImpl>::call, 0);
        rb_define_method(klass, "connect", Method<connectImpl>::call, -1);
        rb_define_method(klass, "disconnect", Method<disconnectImpl>::call, -1);
        rb_define_method(klass, "==", Method<equalImpl>::call, 1);
        rb_define_method(klass, "eql?", Method<equalImpl>::call, 1);
        rb_define_method(klass, "hash", Method<hashImpl>::call, 0);
        rb_define_method(klass, "inspect", Method<inspectImpl>::call, 0);
        rb_define_method(klass, "to_s", Method<inspectImpl>::call, 0);
        rb_define_method(klass, "method_missing", methodMissing, -1);
        rb_define_method(klass, "respond_to_missing?", respondToMissing, 2);
    }

    /// Defines what \p meta adds to its superclass.
    void defineMembers(VALUE klass, const QMetaObject* meta)
    {
        QSet<QByteArray> defined;
        for (int i = meta->methodOffset(); i < meta->methodCount(); ++i)
        {
            const QMetaMethod method = meta->method(i);
            if (method.access() == QMetaMethod::Private || method.methodType() == QMetaMethod::Constructor)
                continue;
            if (meta == &QObject::staticMetaObject && method.methodType() != QMetaMethod::Signal)
                continue;
            if (defined.contains(method.name()))
                continue;
            defined.insert(method.name());
            rb_define_method(klass, method.name().constData(), Method<dispatchImpl>::call, -1);
        }
        for (int i = meta->propertyOffset(); i < meta->propertyCount(); ++i)
        {
            const QMetaProperty property = meta->property(i);
            rb_define_method(klass, property.name(), Method<dispatchImpl>::call, -1);
            if (property.isWritable())
                rb_define_method(klass, (QByteArray(property.name()) + '=').constData(), Method<dispatchImpl>::call, -1);
        }
        for (int i = meta->enumeratorOffset(); i < meta->enumeratorCount(); ++i)
        {
            const QMetaEnum enumerator = meta->enumerator(i);
            for (int j = 0; j < enumerator.keyCount(); ++j)
            {
                const char* const key = enumerator.key(j);
                rb_define_method(klass, key, Method<dispatchImpl>::call, -1);
                const ID id = rb_intern(key);
                if (rb_is_const_id(id) && !rb_const_defined_at(klass, id))
                    rb_const_set(klass, id, INT2NUM(enumerator.value(j)));
            }
        }
    }

    VALUE classFor(const QMetaObject* meta)
    {
        // Never destroyed, for the same reason as the cache of indexOf().
        static auto& classes = *new QHash<const QMetaObject*, VALUE*>;
        if (VALUE* const found = classes.value(meta))
            return *found;

        const VALUE super = meta->superClass() ? classFor(meta->superClass()) : rb_cObject;
        const VALUE klass = rb_class_new(super);
        // The collector does not see the hash, so each class gets a registered slot.
        auto* const slot = new VALUE(klass);
        rb_gc_register_address(slot);
        classes.insert(meta, slot);

        nameClass(klass, meta->className());
        if (!meta->superClass())
            defineRoot(klass);
        defineMembers(klass, meta);
        return klass;
    }

    void freeValue(void* pointer)
    {
        delete static_cast<QVariant*>(pointer);
    }

    size_t valueSize(const void*)
    {
        return sizeof(QVariant);
    }

    const rb_data_type_t valueType = {
        .wrap_struct_name = "Qross::Variant",
        .function = { .dmark = nullptr, .dfree = freeValue, .dsize = valueSize },
        .flags = RUBY_TYPED_FREE_IMMEDIATELY,
    };

    const QVariant& valueOf(VALUE self)
    {
        return *static_cast<const QVariant*>(RTYPEDDATA_DATA(self));
    }

    Result typeNameImpl(VALUE self)
    {
        return fromString(QString::fromLatin1(valueOf(self).typeName()));
    }

    Result sameValueImpl(VALUE self, VALUE other)
    {
        // A type without an equality operator makes no two values equal, not even a value and itself.
        return unwrapValue(other) && (self == other || valueOf(self) == valueOf(other)) ? Qtrue : Qfalse;
    }

    Result inspectValueImpl(VALUE self)
    {
        return fromString(QStringLiteral("#<Qross::Variant of %1>").arg(QString::fromLatin1(valueOf(self).typeName())));
    }

    VALUE valueClass()
    {
        // Never destroyed, for the same reason as the cache of indexOf().
        static VALUE* const slot = [] {
            const VALUE klass = rb_class_new(rb_cObject);
            auto* const registered = new VALUE(klass);
            rb_gc_register_address(registered);
            rb_undef_alloc_func(klass);
            rb_define_method(klass, "typeName", Method<typeNameImpl>::call, 0);
            rb_define_method(klass, "==", Method<sameValueImpl>::call, 1);
            rb_define_method(klass, "inspect", Method<inspectValueImpl>::call, 0);
            rb_define_method(klass, "to_s", Method<inspectValueImpl>::call, 0);
            nameClass(klass, "Variant");
            return registered;
        }();
        return *slot;
    }
}

VALUE Qross::wrapObject(QObject* object)
{
    if (!object)
        return Qnil;
    return rb_data_typed_object_wrap(classFor(object->metaObject()), new QPointer<QObject>(object), &wrapperType);
}

bool Qross::isWrapper(VALUE value)
{
    return RB_TYPE_P(value, T_DATA) && rb_typeddata_is_kind_of(value, &wrapperType);
}

QObject* Qross::unwrapObject(VALUE value)
{
    return isWrapper(value) ? objectOf(value) : nullptr;
}

VALUE Qross::wrapValue(const QVariant& value)
{
    return rb_data_typed_object_wrap(valueClass(), new QVariant(value), &valueType);
}

const QVariant* Qross::unwrapValue(VALUE value)
{
    return RB_TYPE_P(value, T_DATA) && rb_typeddata_is_kind_of(value, &valueType) ? static_cast<const QVariant*>(RTYPEDDATA_DATA(value)) : nullptr;
}
