# index(), data(), setData() and rowCount() are invokable in every model.
for row in range(Fruits.rowCount()):
    # An index is a qross.Variant here: a value to keep and to hand back.
    index = Fruits.index(row, 0)
    Out.say("%d: %s" % (row, Fruits.data(index)))

first = Fruits.index(0, 0)
Fruits.setData(first, Fruits.data(first).upper())
