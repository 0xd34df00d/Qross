// An object with a property that follows another one and a signal of its
// own. It needs a parent, and the script itself, self, is at hand.
var counter = Qt.createQmlObject(
    'import QtQml\n' +
    'QtObject {\n' +
    '    property int count: 0\n' +
    '    property int doubled: count * 2\n' +
    '    signal reached(int limit)\n' +
    '    onCountChanged: if (count === 3) reached(count)\n' +
    '}', self);

counter.reached.connect(function(limit) { Out.say("reached " + limit); });
for (var i = 0; i < 3; ++i) {
    counter.count += 1;
    Out.say("count " + counter.count + ", doubled " + counter.doubled);
}
