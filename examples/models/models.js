// index(), data(), setData() and rowCount() are invokable in every model.
for (var row = 0; row < Fruits.rowCount(); ++row) {
    var index = Fruits.index(row, 0);
    // The engine imports QtQml, which gives an index its members.
    Out.say(index.row + ": " + Fruits.data(index));
}

var first = Fruits.index(0, 0);
Fruits.setData(first, Fruits.data(first).toUpperCase());
