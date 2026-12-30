"""Run with: python3 tests/test_helper.py"""

import json
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import helper
from helper import (
    Problem,
    Worker,
    clip,
    duration,
    make_file,
    money,
    parse_usage,
    screen,
)


def output(*limits, extra=None):
    report = {"rate_limits": {"limits": list(limits), "extra_usage": extra}}
    return '{"type":"system"}\nnot json\n' + json.dumps({"usage_report": report})


FIVE = {
    "kind": "session",
    "percent": 1,
    "resets_at": "1970-01-01T01:00:00+00:00",
    "scope": None,
}
WEEK = {"kind": "weekly_all", "percent": 80.6, "resets_at": None, "scope": None}
FABLE = {
    "kind": "weekly_scoped",
    "percent": 3,
    "resets_at": "1970-01-01T02:00:00+01:00",
    "scope": {"model": {"display_name": "Fable"}},
}
UNKNOWN = {"kind": "something_new", "percent": 9, "resets_at": None}

OPUS = dict(FABLE, scope={"model": {"display_name": "Opus 5 Long Name"}})

both = [("5-hour", 1, 3600), ("Week", 80, 0)]
assert parse_usage(output(FIVE, WEEK, FABLE, UNKNOWN), "max") == (
    both + [("Fable", 3, 3600)],
    None,
)
assert parse_usage(output(FIVE, WEEK, FABLE), "pro") == (both, None)
assert parse_usage(output(FIVE, WEEK, OPUS, FABLE), "max")[0] == both + [
    ("Opus", 3, 3600)
]
for enabled, used, expected in (
    (True, 700, (700, "EUR")),
    (True, 0, (0, "EUR")),
    (True, None, None),
    (False, 0, None),
    (False, 5, (5, "EUR")),
):
    extra = {"is_enabled": enabled, "used_credits": used, "currency": "EUR"}
    assert parse_usage(output(FIVE, WEEK, extra=extra), "max") == (both, expected)
assert money(700, "EUR") == "7.00 EUR" and money(1234, "JPY") == "1234 JPY"

for bad in ("", "{}", output(), '{"usage_report": {"rate_limits": null}}'):
    try:
        parse_usage(bad, "max")
    except Problem:
        continue
    raise AssertionError("expected a Problem")
assert make_file("pro", [("Week", 5, 100), ("5-hour", 0, 0)], None, 50, 3600) == (
    b"plan pro\nupdated 3650\nlimit Week 5 3700\nlimit 5-hour 0 0\nend\n"
)
assert b"\nspent 7.00 EUR\n" in make_file("max", both, (700, "EUR"), 50, 0)
assert b"\nspent 10000000.00 IDR\n" in make_file(
    "max", both, (1000000000, "IDR"), 50, 0
)
assert make_file("max", both, (10000000000, "IDR"), 50, 0) == make_file(
    "max", both, None, 50, 0
)
assert [duration(s) for s in (5, 60, 16200, 594000)] == [
    "<1m",
    "1m",
    "4h 30m",
    "6d 21h",
]


# The countdown must equal the reset time minus the time on a clock, during the whole minute.
for second in (0, 1, 30, 59):
    assert "resets in 4h 0m" in helper.limit_line("5-hour", 4, 14400, second, 80)
assert "resets in 3h 59m" in helper.limit_line("5-hour", 4, 14400, 60, 80)


# The clock offset must be right wherever in a second the measurement starts.
class FakeFlipper(helper.Flipper):
    def __init__(self, ahead):
        self.ahead = ahead

    def command(self, _):
        helper.time.sleep(0.005)
        return helper.time.strftime(
            "%Y-%m-%d %H:%M:%S", helper.time.gmtime(helper.time.time() + self.ahead)
        )


for ahead in (3599.2, 3600.2, -7200):
    assert FakeFlipper(ahead).clock_offset() == round(ahead)


# The live view, in every state a user can meet.
def view(width=80, **state):
    work = Worker()
    vars(work).update(state)
    lines = screen(work, 1000, width)
    text = [helper.re.sub(r"\x1b\[[0-9;]*m", "", line) for line in lines]
    assert all(len(line) <= width for line in text)
    return "\n".join(text)


usage = (
    "max",
    [("5-hour", 100, 17200), ("Week", 0, 0), ("Fable", 85, 900)],
    (700, "EUR"),
)
assert "reading your limits" in view() and "not connected" in view()
ready = view(usage=usage, port="x", sent=1, next_fetch=1272)
assert "Max plan" in ready and "up to date" in ready and "Next update in 4:32" in ready
assert (
    "100%  resets in 4h 30m" in ready
    and "not started" in ready
    and "0%  reset" in ready
)
assert "7.00 EUR spent" in ready
assert helper.GUIDE in view(usage=usage, port="x", sent=1, has_app=False)  # not cut off
assert "Close qFlipper" in view(
    usage=usage, port="x", flipper_problem=Problem(*helper.BUSY)
)
assert "auth login" in view(
    claude_problem=Problem("Not signed in", "Run: claude auth login")
)
view(width=20, usage=usage, port="x", sent=1)
assert clip("\x1b[1mabc\x1b[0mdef", 4) == "\x1b[1mabc\x1b[0md"


# Logins without a paid plan get told so, before anything else is asked.
for plan in (None, "free"):
    status = helper.json.dumps({"loggedIn": True, "subscriptionType": plan})
    helper.claude = lambda *args: status if args[0] == "auth" else 1 / 0
    try:
        helper.read_usage()
        assert False
    except Problem as problem:
        assert "paid" in problem.text and "free plan" in problem.hint


# An expired login still counts as signed in until Claude Code tries to use it.
def problem_without_limits(*logins):
    logins = list(logins)
    helper.claude = lambda *args: (
        json.dumps({"loggedIn": logins.pop(0), "subscriptionType": "max"})
        if args[0] == "auth"
        else output()
    )
    try:
        helper.read_usage()
    except Problem as problem:
        return problem
    raise AssertionError("expected a Problem")


assert "auth login" in problem_without_limits(True, False).hint
assert "claude update" in problem_without_limits(True, True).hint


# If Claude Code's answer changes, the message links to the newest helper, and is not cut off.
status = json.dumps({"loggedIn": True, "subscriptionType": "max"})
helper.claude = lambda *args: status if args[0] == "auth" else output({"new": "format"})
try:
    helper.read_usage()
    raise AssertionError("expected a Problem")
except Problem as problem:
    assert "has changed" in problem.text
    assert "github.com/tommfr38/claude-viewer/releases/latest" in view(
        claude_problem=problem
    )


# The advice names the Python that runs the helper: "py" alone may start a different one.
def pyserial_advice(python):
    real = sys.executable, sys.modules.get("serial")
    sys.executable, sys.modules["serial"] = python, None  # None makes the import fail
    try:
        helper.need_pyserial(ask=False)
    except SystemExit as stop:
        return str(stop)
    finally:
        sys.executable = real[0]
        del sys.modules["serial"]
        if real[1]:
            sys.modules["serial"] = real[1]
    raise AssertionError("expected an exit")


assert pyserial_advice(r"C:\Py\python.exe").endswith(
    r": C:\Py\python.exe -m pip install pyserial"
)
assert r'& "C:\My Py\python.exe" -m pip' in pyserial_advice(r"C:\My Py\python.exe")


# Wireless: a fake Flipper that speaks the same messages, cut into small pieces.
class FakeBluetooth:
    is_connected, mtu_size = True, 23

    def __init__(self, flipper):
        self.flipper, self.files, self.asked = flipper, {}, b""

    async def disconnect(self):
        self.is_connected = False

    async def write_gatt_char(self, _, piece, response):
        assert response and len(piece) <= 20
        self.asked += piece
        size, start = helper.read_varint(self.asked, 0)
        if len(self.asked) < start + size:
            return
        message, self.asked = helper.read_fields(self.asked[start:]), b""
        kind = max(message)
        body = helper.read_fields(message[kind])
        path = body.get(1, b"").decode()
        error, answer = 0, helper.field(4, b"")
        if kind == 35:
            now = helper.time.gmtime(helper.time.time() + 3600)
            parts = (
                now.tm_hour,
                now.tm_min,
                now.tm_sec,
                now.tm_mday,
                now.tm_mon,
                now.tm_year,
            )
            # Like the real one, leaves out zeros.
            date = b"".join(helper.field(i, v) for i, v in enumerate(parts, 1) if v)
            answer = helper.field(36, helper.field(1, date))
        elif kind == 13:
            error = helper.EXIST
        elif kind == 11:
            self.files[path] = helper.read_fields(body[2])[4]
        elif path not in self.files:
            error = helper.NOT_EXIST
        elif kind == 24:
            size = helper.field(3, len(self.files[path])) if self.files[path] else b""
            answer = helper.field(25, helper.field(1, size))
        elif kind == 12:
            del self.files[path]
        elif kind == 30:
            self.files[body[2].decode()] = self.files.pop(path)
        answer = (
            helper.field(1, message[1])
            + (helper.field(2, error) if error else b"")
            + answer
        )
        answer = helper.varint(len(answer)) + answer
        for at in range(0, len(answer), 7):
            self.flipper.on_data(None, answer[at : at + 7])


air = helper.Wireless()
air.answers = helper.asyncio.Queue()
air.client = bluetooth = FakeBluetooth(air)
bluetooth.files[helper.FOLDER + "/usage.txt"] = b"old"
assert (
    helper.send(air, ("max", both, (700, "EUR")), 50) is False
)  # the app is not there
assert bluetooth.files == {
    helper.FOLDER + "/usage.txt": make_file("max", both, (700, "EUR"), 50, 3600)
}
bluetooth.files[helper.APP] = b"x" * 9000
assert helper.send(air, ("max", both, None), 50) is True
assert not helper.requested(air)
bluetooth.files[helper.FOLDER + "/refresh"] = b""  # Up was held
assert helper.requested(air) and not helper.requested(air)
assert "over Bluetooth" in view(usage=usage, port=air, sent=1)
assert "Type the code" in view(usage=usage, port=air, sending=True)
air.close()
assert not bluetooth.is_connected


# The question at the start: Enter means USB, and anything unclear is asked again.
def choice(*answers):
    answers = list(answers)
    helper.input = lambda _: answers.pop(0)
    chosen = helper.choose_wireless()
    assert not answers
    del helper.input
    return chosen


assert not choice("") and not choice("1") and not choice("USB")
assert choice("2") and choice(" BLE ") and choice("what", "bluetooth")


# Pairing on Linux: a failure goes back to the live view, with a hint that fits in a small window.
def pairing(error=None, was_off=False, paired=False):
    """Returns whether it paired, and the Problem that the live view then shows."""
    done, real, port = [], dict(vars(helper)), helper.Wireless()
    port.not_paired = Problem("The Flipper is not paired")

    async def pair():
        done.append(1)
        if error:
            raise error

    async def answer(value):
        return value

    helper.need_service = lambda: False
    helper.is_off, helper.is_paired, helper.pair = (
        lambda: answer(was_off),
        lambda: answer(paired),
        pair,
    )
    screen_of_test, sys.stdout = sys.stdout, open(os.devnull, "w", encoding="utf-8")
    try:
        helper.pair_from_view(port)
    finally:
        sys.stdout.close()
        sys.stdout = screen_of_test
        vars(helper).update(real)
    return bool(done), port.not_paired


assert pairing() == (True, None)
assert pairing(was_off=True, paired=True)[0] is False  # Bluetooth was the only problem
assert pairing(was_off=True) == (True, None)
tried, shown = pairing(Problem("Pair: Authentication Failed"))
assert tried and "Authentication Failed" in shown.text and 'press "p"' in shown.hint
assert len("    > " + shown.hint) <= 80
missing = Problem("No Flipper found over Bluetooth", "Turn on its Bluetooth")
assert pairing(missing) == (True, missing)  # forgetting devices would not help
assert len("    > Turn on its Bluetooth. " + helper.LINUX_PAIR) <= 80


# Other systems never see the Linux part: no --pair, no questions about pairing.
def start(linux, *options, windows=False):
    """Returns what main() did when Bluetooth was chosen."""
    did, real = [], dict(vars(helper))
    terminal = type(
        "Terminal", (), {"isatty": lambda self: True, "write": lambda self, _: None}
    )()
    system = sys.argv, sys.stdin, sys.stdout, sys.stderr
    helper.LINUX, helper.WINDOWS = linux, windows
    helper.need_bleak = lambda ask: did.append("bleak")
    helper.pair_from_view = lambda port: did.append("pairing")
    helper.prepare_windows = lambda again: did.append(("windows", again))
    helper.Wireless = lambda: "air"
    helper.live = lambda port: did.append(port)
    os.environ["TERM"] = "xterm"
    sys.argv, sys.stdin, sys.stdout, sys.stderr = (
        ["helper.py", *options],
        terminal,
        terminal,
        terminal,
    )
    try:
        helper.main()
    except SystemExit:
        did.append("refused")
    finally:
        sys.argv, sys.stdin, sys.stdout, sys.stderr = system
        vars(helper).update(real)
    return did


assert start(True, "--wireless") == ["bleak", "air"]  # straight to the live view
assert start(True, "--pair") == ["bleak", "pairing", "air"]
assert start(False, "--wireless") == ["bleak", "air"]
assert start(False, "--pair") == ["refused"]
assert start(False, "--wireless", windows=True) == ["bleak", ("windows", False), "air"]
assert start(False, "--pair", windows=True) == ["bleak", ("windows", True), "air"]


# "p" in the live view: only on Linux, only over Bluetooth, and only while it fails.
def pair_key(linux, port, problem):
    real, helper.LINUX = helper.LINUX, linux
    try:
        return "p pair" in view(usage=usage, port=port, flipper_problem=problem)
    finally:
        helper.LINUX = real


lost = Problem("No Flipper found over Bluetooth")
assert pair_key(True, air, lost)
assert not pair_key(False, air, lost)
assert not pair_key(True, "x", lost) and not pair_key(True, air, None)
air.not_paired = lost  # waits for the first pairing
assert pair_key(True, air, None) and not pair_key(False, air, None)
air.not_paired = None


# After "p", the helper pairs and comes back to the live view.
views, paired = [True, True, False], []
real = dict(vars(helper))
helper.LINUX = helper.WINDOWS = False
helper.choose_wireless = lambda: False
helper.termios = True
helper.live = lambda port: views.pop(0)
helper.pair_from_view = lambda port: paired.append(1)
terminal = type(
    "Terminal", (), {"isatty": lambda self: True, "write": lambda self, _: None}
)()
system = sys.argv, sys.stdin, sys.stdout
sys.argv, sys.stdin, sys.stdout = ["helper.py"], terminal, terminal
try:
    helper.main()
finally:
    sys.argv, sys.stdin, sys.stdout = system
    vars(helper).update(real)
assert not views and len(paired) == 2


# The worker: sends new numbers once, again after replugging, and keeps trying after a problem.
sent, port = [], ["x"]
helper.Port.find = staticmethod(lambda: port[0])
helper.read_usage = lambda: usage


def fake_send(*args):
    if port == ["busy"]:
        raise Problem(*helper.BUSY)
    sent.append(args)
    return True


asked = []
helper.requested = lambda _: bool(asked and asked.pop())
helper.send = fake_send
work = Worker()
work.step()
work.step()
assert len(sent) == 1 and work.sent
port[0] = None
work.step()
port[0] = "busy"
work.step()
assert len(sent) == 1 and work.flipper_problem
port[0] = "x"
work.step()
assert len(sent) == 2 and not work.flipper_problem
work.refresh()
work.step()
assert len(sent) == 3
asked.append(True)  # Up was held on the Flipper
work.next_poll = 0
work.step()
work.next_poll = 0
work.step()
assert len(sent) == 4
work = Worker("air")  # Bluetooth was chosen, so a plugged-in cable does not matter
work.step()
assert work.port == "air" and sent[-1][0] == "air"
helper.requested = lambda _: None  # the Flipper cannot be reached
port[0] = "busy"  # makes sending fail too
work.next_poll = 0
work.step()
assert work.flipper_problem and not work.sent
port[0] = "x"
work.step()
assert work.sent and not work.flipper_problem
work = (
    Worker()
)  # over USB, a failed check only means that the port is busy for a moment
work.step()
count = len(sent)
work.next_poll = 0
work.step()
assert len(sent) == count and work.sent and not work.flipper_problem
print("ok")
