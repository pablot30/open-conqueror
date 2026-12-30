"""The UNO restarts into its factory bootloader when asked, with no reset wire (D2)."""

REQUIREMENTS = ["D2"]
MOVES = False
NEEDS_FRESH_START = True  # USB only: the camera board can't pass on the bootloader's bytes yet
SETUP = "Robot connected over USB, Upload-Cam switch on Upload. Main power can be on or off."
BRIEF = """Nothing should move and there's nothing to do; it takes about 10 seconds. The
UNO restarts twice, so the status LED may freeze for a second each time. The camera may twitch
as it does at power-on. Nothing is written to the UNO: the test only reads."""


def run(t):
    from conq import bootloader, protocol

    robot = t.robot

    def request():
        since = robot.now()
        robot.send(protocol.BOOTLOADER)
        return robot.wait_for(lambda: robot.received(since, "U"), 1.0)

    before = robot.version()

    t.step("Ask for the bootloader, and talk to it")
    answer = request()
    if not t.check("the firmware accepts the request", bool(answer) and answer[-1].body == "U,1",
                   answer[-1].body if answer else "no answer", ["D2"]):
        return
    with robot.raw_serial() as port:
        port.baudrate = bootloader.BAUD
        loader = bootloader.Bootloader(port)
        # The port stayed open, so the USB cable's reset can't be what started it.
        found = t.check("the bootloader answers", loader.sync(), "", ["D2"])
        if found:
            signature = loader.signature()
            t.check("it's an ATmega328P", signature == bootloader.ATMEGA328P, signature.hex(" "))
            first = loader.read(bootloader.START, len(bootloader.FIRST_BYTES))
            t.check("flash reads back correctly", first == bootloader.FIRST_BYTES, first.hex(" "))
            loader.leave()
    back = robot.now()
    t.check("the firmware starts again", bool(robot.wait_for(lambda: robot.telemetry(back), 4.0)))
    t.check("and it's the same firmware", robot.version() == before)

    t.step("Ask again, and stay silent")
    if not t.check("the firmware accepts the request again", bool(request())):
        return
    asked = robot.now()
    t.wait(0.3)
    samples = robot.wait_for(lambda: robot.telemetry(asked + 0.3), 5.0)
    t.check("the firmware starts again by itself", bool(samples),
            f"after {samples[0][0] - asked:.1f} s" if samples else "nothing after 5 s", ["D2"])
