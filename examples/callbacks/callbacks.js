// Any object will do; C++ calls its methods by name.
var tally = {
    total: 0,
    visit: function(name, count) {
        this.total += count;
        Inventory.say(name + ": " + count);
    }
};
Inventory.each(tally);

// A function for C++ to call once the script has run.
function report(unit) {
    return tally.total + " " + unit + " in all";
}
