# Copyright 2026 Timothy Place
"""The notebooks' bridge over catenae's own library, where it plays a chain from a MIDI queue: what
it refuses before the C call (a played row bound as a chain, a clock's spec or a reading that is
not a 32-bit unsigned word, a call that names no reading), what a handler raises, raised when the
C call has returned, and the two counts. capi.TheBridgePlaysAChainFromAMidiQueue passes when it
prints its line.

    python3 bridge.py CATENAE_ROOT LIBRARY
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(sys.argv[1]) / "notebooks"))

import numpy as np  # noqa: E402

import catenae_py  # noqa: E402

FRAMES = 64  # a call, and the clock's latency
SILENCE = np.zeros((FRAMES, 2), dtype=np.float32)
FREQUENCY = np.full(FRAMES, 440.0 / 24000.0, dtype=np.float32)
CUTOFF = np.full(FRAMES, 0.1, dtype=np.float32)
NOTE_ON = 0x20903C64  # MIDI 1.0's Note On in a packet of type 2: group 0, channel 0, note 60
failed = []


def check(name: str, passed: bool) -> None:
    print(f"{'ok    ' if passed else 'FAILED'} {name}")
    if not passed:
        failed.append(name)


def raises(kind, said: str, call) -> bool:
    """Whether `call` raises exactly a `kind` whose words hold `said`."""
    try:
        call()
    except Exception as error:  # the kind is compared below
        return type(error) is kind and said in str(error)
    return False


def run(voice, call: int, handle=None) -> np.ndarray:
    """Call `call` of FRAMES frames of silence, a counter of one tick a frame."""
    return voice.call_once(SILENCE, call * FRAMES, handle, frequency=FREQUENCY, cutoff=CUTOFF)


lib = catenae_py.load(sys.argv[2])
print(lib)

# A played row is bound by play() alone, and play() binds nothing else.
check("chain() refuses a played row and names play()",
      raises(TypeError, 'lib.play(\'midi_voice\'', lambda: lib.chain("midi_voice")))
check("play() refuses a row that is not played and names chain()",
      raises(TypeError, 'lib.chain(\'midi_pitch\'', lambda: lib.play("midi_pitch", 1, 1, FRAMES)))
check("chain() still binds a chain", lib.chain("midi_pitch").name == "midi_pitch")

# The clock's spec: a number that is not a 32-bit unsigned word is refused here, where ctypes would
# keep its low 32 bits; a spec of words that from_spec() refuses is the library's status.
check("a numerator past 32 bits is refused",
      raises(ValueError, "ticks_numerator is 4294967297", lambda: lib.play("midi_voice", 2**32 + 1, 1, FRAMES)))
check("a denominator below 0 is refused",
      raises(ValueError, "ticks_denominator is -1", lambda: lib.play("midi_voice", 1, -1, FRAMES)))
check("a latency past 32 bits is refused",
      raises(ValueError, "latency_frames is 4294967360", lambda: lib.play("midi_voice", 1, 1, 2**32 + FRAMES)))
check("a numerator that is no integer is refused",
      raises(TypeError, "ticks_numerator is 1000.0", lambda: lib.play("midi_voice", 1000.0, 1, FRAMES)))
check("a denominator of 0 is the library's status",
      raises(catenae_py.CatenaeError, "invalid_argument", lambda: lib.play("midi_voice", 1, 0, FRAMES)))
check("the largest word is a word", not raises(ValueError, "", lambda: lib.play("midi_voice", 0xFFFFFFFF, 1, FRAMES)))

voice = lib.play("midi_voice", 1, 1, FRAMES)

# A call names its reading: none is not a reading of 0.
check("a call with no reading is refused",
      raises(TypeError, "ticks", lambda: voice.call_once(SILENCE, frequency=FREQUENCY, cutoff=CUTOFF)))
check("process(), which names no reading, is refused and names call_once()",
      raises(TypeError, "call_once(frames, ticks", lambda: voice.process(SILENCE, frequency=FREQUENCY, cutoff=CUTOFF)))
check("a reading below 0 is refused",
      raises(ValueError, "reading is -1", lambda: voice.call_once(SILENCE, -1, None, frequency=FREQUENCY, cutoff=CUTOFF)))
check("a producer's reading past 32 bits is refused",
      raises(ValueError, "reading is 4294967296", lambda: voice.feed(b"\x90\x3c\x64", 2**32)))
check("a pushed packet's reading past 32 bits is refused",
      raises(ValueError, "reading is 4294967296", lambda: voice.push((NOTE_ON, 0, 0, 0), 2**32)))
check("a pushed word past 32 bits is refused",
      raises(ValueError, "word is 4294967296", lambda: voice.push((2**32, 0, 0, 0), 0)))
check("nothing refused above reached the queue or the clock", voice.dropped() == 0 and voice.late() == 0)

# A handler is handed each packet, and may set a parameter: the voice sounds.
heard = []


def opens(words, frame):
    heard.append((words[0], frame))
    voice.set("level", 0.5)


voice.push((NOTE_ON, 0, 0, 0), 0)  # before any buffer: stamped 0, due at frame 64
quiet = run(voice, 0, opens)
loud = run(voice, 1, opens)
check("a packet is handed to the handler at its frame", heard == [(0x40903C00, 0)])
check("the handler's setter is heard", not quiet.any() and bool(np.abs(loud).max() > 0.01))

# What a handler raises is raised by the call, after it: the first of a call's, the handler not
# called again in that call, the packets taken all the same and the row whole for the next call.
calls = []


def breaks(words, frame):
    calls.append(words[0])
    raise KeyError(f"no handler for {words[0]:08X}")


voice.push((NOTE_ON + 0x100, 0, 0, 0), 2 * FRAMES)  # two packets due at frame 192, call 3's first
voice.push((NOTE_ON + 0x200, 0, 0, 0), 2 * FRAMES)
run(voice, 2, breaks)
check("a call with no packet due raises nothing", calls == [])
check("the first exception of a call is raised when the call returns",
      raises(KeyError, "no handler for 40903D00", lambda: run(voice, 3, breaks)))
check("the handler is not called again in that call", calls == [0x40903D00])
heard.clear()
after = run(voice, 4, opens)
check("both packets were taken, and the next call is whole", heard == [] and after.shape == (FRAMES, 2))


class Stop(BaseException):
    """What is no Exception, as a KeyboardInterrupt is not."""


def stops(words, frame):
    raise Stop()


voice.push((NOTE_ON, 0, 0, 0), 4 * FRAMES)
try:
    run(voice, 5, stops)
    check("an interrupt in a handler is raised too", False)
except Stop:
    check("an interrupt in a handler is raised too", True)

# The two counts, each by its own name: 70 into a queue of 64 drop six; a packet stamped three
# buffers ago is late.
check("the queue's capacity is the manifest's", voice.capacity == 64)
for note in range(70):
    voice.push((NOTE_ON + (note << 8), 0, 0, 0), 5 * FRAMES)
check("the dropped count is what the queue had no room for", voice.dropped() == 6 and voice.late() == 0)
heard.clear()
run(voice, 6, opens)
check("the 64 kept are handed over on time", len(heard) == 64 and voice.late() == 0)
run(voice, 7)
run(voice, 8)
voice.push((NOTE_ON, 0, 0, 0), 5 * FRAMES)  # due at frame 448, and call 9 begins at 576
run(voice, 9, opens)
check("the late count is what was applied after its frame", voice.late() == 1 and voice.dropped() == 6)

# A packet of type 2 that is no channel voice message is no error, and is queued nowhere.
heard.clear()
voice.push((0x20103C64, 0, 0, 0), 9 * FRAMES)
run(voice, 10, opens)
run(voice, 11, opens)
check("a type 2 packet that is no message is queued nowhere", heard == [] and voice.dropped() == 6)

# A reset is the row's init: both counts 0 again.
voice.reset()
check("a reset zeroes both counts", voice.dropped() == 0 and voice.late() == 0)

print(f"CATENAE_PY ok={int(not failed)}")
sys.exit(1 if failed else 0)
