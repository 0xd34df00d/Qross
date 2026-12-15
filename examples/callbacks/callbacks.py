# Any object will do; C++ calls its methods by name.
class Tally:
    def __init__(self):
        self.total = 0

    def visit(self, name, count):
        self.total += count
        Inventory.say("%s: %d" % (name, count))


tally = Tally()
Inventory.each(tally)


# A function for C++ to call once the script has run.
def report(unit):
    return "%d %s in all" % (tally.total, unit)
