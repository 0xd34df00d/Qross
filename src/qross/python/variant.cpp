/**********************************************************************
 * Qross - scripting bridge for Qt applications.
 * Copyright (C) 2004-2006 Sebastian Sauer <mail@dipe.org>
 *
 * SPDX-License-Identifier: LGPL-2.0-or-later
 **********************************************************************/

#include "variant.h"
#include <datetime.h>
#include <limits>
#include <QtCore/QCborValue>
#include <QtCore/QDateTime>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonValue>
#include <QtCore/QRect>
#include <QtCore/QTimeZone>
#include <QtCore/QUrl>
#include <QtGui/QColor>
#include "../core/manager.h"
#include "../core/object.h"
#include "bridge.h"
#include "handle.h"
#include "interpreter.h"
#include "object.h"
#include "ref.h"
#include "wrapper.h"

using namespace Qross;

namespace
{
    MetaTypeHandler* handlerOf(QMetaType type)
    {
        const Manager* const manager = pythonManager();
        return manager ? manager->metaTypeHandler(type.name()) : nullptr;
    }

    void importDateTime()
    {
        if (!PyDateTimeAPI)
            PyDateTime_IMPORT;
    }

    PyObject* fromString(const QString& string)
    {
        // Decoded as UTF-16 rather than UTF-8 so that a lone surrogate, which both sides can hold, survives.
        int byteOrder = Q_BYTE_ORDER == Q_LITTLE_ENDIAN ? -1 : 1;
        return PyUnicode_DecodeUTF16(reinterpret_cast<const char*>(string.constData()), string.size() * 2, "surrogatepass", &byteOrder);
    }

    PyObject* fromList(const QVariantList& list)
    {
        Ref result(PyList_New(list.size()));
        if (!result)
            return nullptr;
        for (qsizetype i = 0; i < list.size(); ++i)
        {
            PyObject* const item = toPython(list[i]);
            if (!item)
                return nullptr;
            PyList_SET_ITEM(result.get(), i, item);
        }
        return result.release();
    }

    PyObject* fromMap(const QVariantMap& map)
    {
        Ref result(PyDict_New());
        if (!result)
            return nullptr;
        for (auto it = map.cbegin(); it != map.cend(); ++it)
        {
            const Ref key(fromString(it.key()));
            const Ref value(toPython(it.value()));
            if (!key || !value || PyDict_SetItem(result.get(), key.get(), value.get()) < 0)
                return nullptr;
        }
        return result.release();
    }

    PyObject* fromDateTime(const QDateTime& dateTime)
    {
        if (!dateTime.isValid())
            Py_RETURN_NONE;
        const QDate date = dateTime.date();
        const QTime time = dateTime.time();
        // Local time stays naive, which Python reads as local time too; anything else carries its offset.
        Ref zone = Ref::borrowed(Py_None);
        if (dateTime.timeSpec() != Qt::LocalTime)
        {
            const Ref offset(PyDelta_FromDSU(0, dateTime.offsetFromUtc(), 0));
            zone = Ref(offset ? PyTimeZone_FromOffset(offset.get()) : nullptr);
            if (!zone)
                return nullptr;
        }
        return PyDateTimeAPI->DateTime_FromDateAndTime(date.year(), date.month(), date.day(), time.hour(), time.minute(), time.second(), time.msec() * 1000, zone.get(), PyDateTimeAPI->DateTimeType);
    }

    PyObject* fromColor(const QColor& color)
    {
        if (!color.isValid())
            Py_RETURN_NONE;
        return fromString(color.name(color.alpha() == 255 ? QColor::HexRgb : QColor::HexArgb));
    }

    std::optional<QVariant> fromLong(PyObject* object)
    {
        int overflow = 0;
        const long long value = PyLong_AsLongLongAndOverflow(object, &overflow);
        if (overflow > 0)
        {
            const unsigned long long large = PyLong_AsUnsignedLongLong(object);
            if (!PyErr_Occurred())
                return QVariant(qulonglong(large));
            PyErr_Clear();
        }
        if (overflow != 0)
        {
            const double approximate = PyLong_AsDouble(object);
            if (PyErr_Occurred())
                return std::nullopt;
            return QVariant(approximate);
        }
        if (value >= std::numeric_limits<int>::min() && value <= std::numeric_limits<int>::max())
            return QVariant(int(value));
        return QVariant(qlonglong(value));
    }
}

QString Qross::toString(PyObject* object)
{
    const Py_ssize_t length = PyUnicode_GET_LENGTH(object);
    switch (PyUnicode_KIND(object))
    {
    case PyUnicode_1BYTE_KIND:
        return QString::fromLatin1(reinterpret_cast<const char*>(PyUnicode_1BYTE_DATA(object)), length);
    case PyUnicode_2BYTE_KIND:
        return QString(reinterpret_cast<const QChar*>(PyUnicode_2BYTE_DATA(object)), length);
    default:
        break;
    }
    // A code point beyond the BMP takes a surrogate pair; a surrogate code point, which Python allows, stays a lone one.
    QString result;
    result.reserve(length);
    const Py_UCS4* const data = PyUnicode_4BYTE_DATA(object);
    for (Py_ssize_t i = 0; i < length; ++i)
        result += QChar::fromUcs4(data[i]);
    return result;
}

PyObject* Qross::toPython(const QVariant& value)
{
    const QMetaType type = value.metaType();
    switch (type.id())
    {
    case QMetaType::UnknownType:
    case QMetaType::Nullptr:
        Py_RETURN_NONE;
    case QMetaType::Bool:
        return PyBool_FromLong(value.toBool());
    case QMetaType::Int:
    case QMetaType::Short:
    case QMetaType::Char:
    case QMetaType::SChar:
    case QMetaType::Long:
    case QMetaType::LongLong:
        return PyLong_FromLongLong(value.toLongLong());
    case QMetaType::UInt:
    case QMetaType::UShort:
    case QMetaType::UChar:
    case QMetaType::ULong:
    case QMetaType::ULongLong:
        return PyLong_FromUnsignedLongLong(value.toULongLong());
    case QMetaType::Float:
    case QMetaType::Double:
        return PyFloat_FromDouble(value.toDouble());
    case QMetaType::QString:
        return fromString(value.toString());
    case QMetaType::QChar:
        return fromString(QString(value.toChar()));
    case QMetaType::QByteArray: {
        const QByteArray bytes = value.toByteArray();
        return PyBytes_FromStringAndSize(bytes.constData(), bytes.size());
    }
    case QMetaType::QStringList:
    case QMetaType::QVariantList:
        return fromList(value.toList());
    case QMetaType::QVariantMap:
    case QMetaType::QVariantHash:
        return fromMap(value.toMap());
    case QMetaType::QUrl:
        return fromString(value.toUrl().toString());
    case QMetaType::QColor:
        return fromColor(value.value<QColor>());
    case QMetaType::QSize: {
        const QSize size = value.toSize();
        return Py_BuildValue("(ii)", size.width(), size.height());
    }
    case QMetaType::QSizeF: {
        const QSizeF size = value.toSizeF();
        return Py_BuildValue("(dd)", size.width(), size.height());
    }
    case QMetaType::QPoint: {
        const QPoint point = value.toPoint();
        return Py_BuildValue("(ii)", point.x(), point.y());
    }
    case QMetaType::QPointF: {
        const QPointF point = value.toPointF();
        return Py_BuildValue("(dd)", point.x(), point.y());
    }
    case QMetaType::QRect: {
        const QRect rect = value.toRect();
        return Py_BuildValue("(iiii)", rect.x(), rect.y(), rect.width(), rect.height());
    }
    case QMetaType::QRectF: {
        const QRectF rect = value.toRectF();
        return Py_BuildValue("(dddd)", rect.x(), rect.y(), rect.width(), rect.height());
    }
    case QMetaType::QDateTime:
        importDateTime();
        return fromDateTime(value.toDateTime());
    case QMetaType::QDate: {
        importDateTime();
        const QDate date = value.toDate();
        if (!date.isValid())
            Py_RETURN_NONE;
        return PyDate_FromDate(date.year(), date.month(), date.day());
    }
    case QMetaType::QTime: {
        importDateTime();
        const QTime time = value.toTime();
        if (!time.isValid())
            Py_RETURN_NONE;
        return PyTime_FromTime(time.hour(), time.minute(), time.second(), time.msec() * 1000);
    }
    case QMetaType::QJsonValue:
        return toPython(value.toJsonValue().toVariant());
    case QMetaType::QJsonDocument:
        return toPython(value.toJsonDocument().toVariant());
    case QMetaType::QCborValue:
        return toPython(value.value<QCborValue>().toVariant());
    default:
        break;
    }

    if (type == QMetaType::fromType<Object::Ptr>())
    {
        const Object::Ptr object = value.value<Object::Ptr>();
        if (auto* const python = dynamic_cast<PythonObject*>(object.data()))
            return python->object();
        Py_RETURN_NONE;
    }

    if (MetaTypeHandler* const handler = handlerOf(type))
    {
        void* const pointer = (type.flags() & QMetaType::IsPointer) ? *static_cast<void* const*>(value.constData()) : const_cast<void*>(value.constData());
        const QVariant handled = handler->callHandler(pointer);
        if (handled.metaType() != type)
            return toPython(handled);
    }

    if (type.flags() & QMetaType::PointerToQObject)
        return wrapObject(*static_cast<QObject* const*>(value.constData()));
    if (type.flags() & QMetaType::IsEnumeration)
        return PyLong_FromLongLong(value.toLongLong());
    // canConvert() answers for the type; whether this value converts shows only when it does.
    if (QVariant list = value; list.convert(QMetaType::fromType<QVariantList>()))
        return fromList(list.toList());
    if (QVariant map = value; map.convert(QMetaType::fromType<QVariantMap>()))
        return fromMap(map.toMap());

    // A handle would carry the address and nothing that says when it dangles. What a pointer points to is for a type
    // handler to make something of.
    if (type.flags() & QMetaType::IsPointer)
    {
        PyErr_Format(PyExc_TypeError, "cannot convert a value of type %s to Python: pointers take a type handler", type.name());
        return nullptr;
    }
    if (PyObject* const bound = toBinding(value))
        return bound;
    return wrapValue(value);
}

std::optional<QVariant> Qross::toVariant(PyObject* object)
{
    if (!object || object == Py_None)
        return QVariant();
    if (PyBool_Check(object))
        return QVariant(object == Py_True);
    if (PyLong_Check(object))
        return fromLong(object);
    if (PyFloat_Check(object))
        return QVariant(PyFloat_AsDouble(object));
    if (PyUnicode_Check(object))
        return QVariant(toString(object));
    if (PyBytes_Check(object))
        return QVariant(QByteArray(PyBytes_AS_STRING(object), PyBytes_GET_SIZE(object)));
    if (PyByteArray_Check(object))
        return QVariant(QByteArray(PyByteArray_AS_STRING(object), PyByteArray_GET_SIZE(object)));
    if (PyList_Check(object) || PyTuple_Check(object))
    {
        QVariantList list;
        const Py_ssize_t count = PySequence_Size(object);
        if (count < 0)
            return std::nullopt;
        for (Py_ssize_t i = 0; i < count; ++i)
        {
            const Ref item(PySequence_GetItem(object, i));
            const auto value = item ? toVariant(item.get()) : std::nullopt;
            if (!value)
                return std::nullopt;
            list << *value;
        }
        return QVariant(list);
    }
    if (PyDict_Check(object))
    {
        // Converting a key or value can run Python code that changes the dictionary.
        // Keep the entries alive and iterate a snapshot across those callbacks.
        const Ref entries(PyDict_Items(object));
        if (!entries)
            return std::nullopt;
        QVariantMap map;
        const Py_ssize_t count = PyList_GET_SIZE(entries.get());
        for (Py_ssize_t i = 0; i < count; ++i)
        {
            PyObject* const entry = PyList_GET_ITEM(entries.get(), i);
            PyObject* const key = PyTuple_GET_ITEM(entry, 0);
            PyObject* const value = PyTuple_GET_ITEM(entry, 1);
            const Ref name(PyObject_Str(key));
            const auto converted = name ? toVariant(value) : std::nullopt;
            if (!converted)
                return std::nullopt;
            map.insert(toString(name.get()), *converted);
        }
        return QVariant(map);
    }
    if (isWrapper(object))
        return QVariant::fromValue(unwrapObject(object));
    if (const QVariant* const held = unwrapValue(object))
        return *held;

    importDateTime();
    if (PyDateTime_Check(object))
    {
        const QDate date(PyDateTime_GET_YEAR(object), PyDateTime_GET_MONTH(object), PyDateTime_GET_DAY(object));
        const QTime time(PyDateTime_DATE_GET_HOUR(object), PyDateTime_DATE_GET_MINUTE(object), PyDateTime_DATE_GET_SECOND(object), PyDateTime_DATE_GET_MICROSECOND(object) / 1000);
        if (PyDateTime_DATE_GET_TZINFO(object) == Py_None)
            return QVariant(QDateTime(date, time));
        const Ref offset(PyObject_CallMethod(object, "utcoffset", nullptr));
        if (!offset)
            return std::nullopt;
        // A tzinfo may answer None, which leaves the datetime naive after all.
        if (!PyDelta_Check(offset.get()))
            return QVariant(QDateTime(date, time));
        const int seconds = PyDateTime_DELTA_GET_DAYS(offset.get()) * 86400 + PyDateTime_DELTA_GET_SECONDS(offset.get());
        const int microseconds = PyDateTime_DELTA_GET_MICROSECONDS(offset.get());
        // Qt holds whole-second offsets within sixteen hours of UTC; any other datetime becomes UTC at the same instant.
        if (const QTimeZone zone = QTimeZone::fromSecondsAheadOfUtc(seconds); zone.isValid() && !microseconds)
            return QVariant(QDateTime(date, time, zone));
        return QVariant(QDateTime(date, time, QTimeZone::UTC).addMSecs(-(qint64(seconds) * 1000 + microseconds / 1000)));
    }
    if (PyDate_Check(object))
        return QVariant(QDate(PyDateTime_GET_YEAR(object), PyDateTime_GET_MONTH(object), PyDateTime_GET_DAY(object)));
    if (PyTime_Check(object))
        return QVariant(QTime(PyDateTime_TIME_GET_HOUR(object), PyDateTime_TIME_GET_MINUTE(object), PyDateTime_TIME_GET_SECOND(object), PyDateTime_TIME_GET_MICROSECOND(object) / 1000));

    const std::optional<QVariant> bound = fromBinding(object);
    if (!bound || bound->isValid())
        return bound;
    return QVariant::fromValue(Object::Ptr(new PythonObject(object)));
}
