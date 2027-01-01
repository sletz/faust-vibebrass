// An impulse from a musician alone in a hall, for tests/compare_room.py. It comes once the program has prepared the hall: 2048 samples
vb = library("vibebrass.lib");
ba = library("basics.lib");
scene = vb.room[hall = nentry("hall", 1, 0, 3, 1) : int; array = nentry("array", 2, 0, 6, 1) : int; back = nentry("back", 2.8, -3, 20, 0.01); height = nentry("height", 1.8, 0.5, 12, 0.01);];
at(j) = ba.take(j + 1, (nentry("x", 0, 0, 100, 0.0001), nentry("y", 0, 0, 100, 0.0001), nentry("z", 0, 0, 100, 0.0001), nentry("sideways", 0, -1, 1, 0.0001), nentry("onward", 0, -1, 1, 0.0001), nentry("upward", 0, -1, 1, 0.0001)));
instrument = environment { kind = nentry("kind", 0, 0, 3, 1) : int; };
process = (1 - 1') : @(2048) : *(vb.balance(instrument, 1)) <: vb.soloist(scene, at(0), at(1), at(2), at(3), at(4), at(5));
