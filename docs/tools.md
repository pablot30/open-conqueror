# Tools

Everything this project needs installed on a computer, and how to remove it. When we add a tool, it goes here in the same change. When we stop needing one, we remove it and take it off this list.

## Repository setup

After cloning, turn on the project's git hooks once:

```
git config core.hooksPath .githooks
```

The pre-push hook refuses direct pushes to `main`, force pushes, and deleting `main` or a `release/` branch. Deleting merged work branches is allowed. GitHub enforces the same rules with the ruleset in `.github/rulesets/protect-main.json`, applied once when the repo went public; the hook just catches mistakes earlier. To apply it again, for example on a fork:

```
gh api repos/pablot30/open-conqueror/rulesets --method POST --input .github/rulesets/protect-main.json
```

Dependabot watches our dependencies on GitHub: the Python packages in `host/pyproject.toml` and the GitHub Actions in CI. It opens a pull request when one has a known security hole, and once a week when a newer version is out (`.github/dependabot.yml`). Its pull requests go through CI like any other, except the check of branch names and linked issues (decision 0009), which they can't follow. Codex doesn't review pull requests opened by a bot, so Claude asks it to at the start of a session, and merges them when the review is clean (`AGENTS.md`, Git). If they become too many to handle that way, we automate the review on GitHub. To stop the weekly ones, delete that file; security updates are a switch in the repo's settings, under "Advanced Security".

## Rules

- Install with the system's package manager: Homebrew on macOS, the distro's on Linux, winget on Windows.
- Python packages go in a virtual environment inside the project, never globally.
- Avoid curl-pipe installers and global npm or pip installs. If there's no alternative, note why here.
- Install a tool only when a step needs it.

## Installed

### arduino-cli, its cores and the Servo library

arduino-cli compiles and flashes both firmwares. Its cores add each board's compiler and upload tools; the AVR core also includes avrdude, which we use for firmware backups. **Needed since:** stage 1, and through stage 2 at least. The `arduino:renesas_uno` core is for the Wi-Fi dongle, an Arduino UNO R4 WiFi ([firmware/dongle](../firmware/dongle/README.md)). The dongle is parked, but its firmware stays in the repo and CI still builds it, so the core stays until our camera firmware joins the home Wi-Fi in stage 3.

| | macOS | Linux | Windows |
|---|---|---|---|
| Install | `brew install arduino-cli` | distro package if there is one, otherwise `brew install arduino-cli` | `winget install ArduinoSA.CLI` |
| Update | `brew upgrade arduino-cli` | same as install method | `winget upgrade ArduinoSA.CLI` |
| Uninstall | `brew uninstall arduino-cli` | same as install method | `winget uninstall ArduinoSA.CLI` |

**Cores and libraries: one copy each, managed by arduino-cli.** The versions we build with are pinned in `scripts/dev.py`: `arduino:avr` 1.8.8, `arduino:renesas_uno` 1.6.0 and the Servo library 1.3.0. On every system:

| | Command |
|---|---|
| Install or fix the pinned versions | `python scripts/dev.py setup` |
| Update | change the pin in `scripts/dev.py`, then run `python scripts/dev.py setup` |
| Uninstall | `arduino-cli core uninstall arduino:avr`, `arduino-cli core uninstall arduino:renesas_uno`, `arduino-cli lib uninstall Servo` |

`dev.py build` checks the installed versions and stops if they differ, rather than downloading its own copy. We don't use arduino-cli build profiles (`sketch.yaml` with `platforms:`): they keep a second copy of every core in an `internal` folder, about 1 GB for our two boards.

Where arduino-cli keeps things:

| | macOS | Linux | Windows |
|---|---|---|---|
| Cores and their tools | `~/Library/Arduino15` | `~/.arduino15` | `%LOCALAPPDATA%\Arduino15` |
| Libraries | `~/Documents/Arduino/libraries` | `~/Arduino/libraries` | `Documents\Arduino\libraries` |
| Build cache, cleared by arduino-cli after 30 days | `~/Library/Caches/arduino` | `~/.cache/arduino` | `%LOCALAPPDATA%\arduino` |

`arduino-cli cache clean` empties its download cache (`staging` in the cores folder). Other Arduino work on the same computer may share these folders, so remove individual cores and libraries rather than whole folders. To remove arduino-cli completely, uninstall it and then delete the three folders above.

We've only used the macOS commands so far.

### esptool

Reads and writes the camera board's flash. We use it for firmware backups, and for flashing [our own firmware](../firmware/camera/README.md). **Needed since:** stage 1, and through stage 3 at least.

| | macOS | Linux | Windows |
|---|---|---|---|
| Install | `brew install esptool` | distro package if there is one, such as `esptool` on Debian, Ubuntu and Fedora; otherwise a Python virtual environment | `pip install esptool` inside a Python virtual environment |
| Update | `brew upgrade esptool` | same as install method | `pip install --upgrade esptool` in the environment |
| Uninstall | `brew uninstall esptool`, then `brew autoremove` | same as install method | delete the virtual environment |

On macOS, Homebrew also installs `cffi`, `cryptography` and `libyaml` for it if they aren't already there. `brew autoremove` removes them again once nothing else needs them.

We've only used the macOS commands so far.

### Python 3.10 or newer

Runs `scripts/dev.py`, which builds, tests and flashes the firmware, and the `conq` command from the host package. **Needed since:** stage 2.

| | macOS | Linux | Windows |
|---|---|---|---|
| Install | `brew install python` | distro package, such as `python3` | `winget install Python.Python.3.12` |
| Update | `brew upgrade python` | same as install method | `winget upgrade Python.Python.3.12` |
| Uninstall | `brew uninstall python` | same as install method | `winget uninstall Python.Python.3.12` |

The host package in `host/` provides the `conq` command. Its one dependency for everyday use, pyserial, is pinned in `host/pyproject.toml`. Install it in editable mode into a virtual environment in the repo's `.venv/` folder, which git ignores:

```
python -m venv .venv
.venv/bin/pip install -e host          (macOS and Linux)
.venv\Scripts\pip install -e host      (Windows)
```

To sign updates for the [camera board](../firmware/camera/README.md#wi-fi-and-updates), install `"host[signing]"` instead of `host`. That adds the `cryptography` package, also pinned there and also removed with `.venv/`. The key it makes is in `.open-conqueror` in your home folder, outside the repo; delete that folder to remove it.

Then run `.venv/bin/conq`, or `.venv\Scripts\conq` on Windows, or activate the environment and run `conq`. Editable mode means changes to the code take effect without reinstalling. To remove it, delete `.venv/`.

### CMake and a C++ compiler

Build and run the firmware's unit tests on the computer. **Needed since:** stage 2.

| | macOS | Linux | Windows |
|---|---|---|---|
| Install | `brew install cmake`, and the compiler from `xcode-select --install` | distro packages, such as `cmake` and `g++` | `winget install Kitware.CMake` and `winget install Microsoft.VisualStudio.2022.BuildTools`, choosing the C++ workload |
| Update | `brew upgrade cmake` | same as install method | `winget upgrade` with the same IDs |
| Uninstall | `brew uninstall cmake` | same as install method | `winget uninstall` with the same IDs |

### cppcheck, optional

CI runs it on every pull request, so it doesn't need to be on your computer. Install it only to run `python scripts/dev.py lint` locally: `brew install cppcheck` on macOS, the distro's `cppcheck` package on Linux, or `winget install Cppcheck.Cppcheck` on Windows. Remove it the same way.

### ESP-IDF, only in CI

Espressif's tools for building the camera board's firmware ([firmware/camera](../firmware/camera/README.md)). CI runs version 5.5.7 in Espressif's own container, `espressif/idf:v5.5.7`, and keeps the image, so it doesn't need to be on your computer.

### Doxygen, optional

Builds the interface pages and checks the interface comments, with `python scripts/dev.py apidocs` ([interface comments](coding.md)). CI runs it on every pull request, so it doesn't need to be on your computer. **Needed since:** stage 2.

| | macOS | Linux | Windows |
|---|---|---|---|
| Install | `brew install doxygen` | distro package, such as `doxygen` | `winget install DimitriVanHeesch.Doxygen` |
| Update | `brew upgrade doxygen` | same as install method | `winget upgrade DimitriVanHeesch.Doxygen` |
| Uninstall | `brew uninstall doxygen` | same as install method | `winget uninstall DimitriVanHeesch.Doxygen` |

CI uses Ubuntu 24.04's package. The pages go to `build/apidocs/`, which git ignores; delete it to remove them. We haven't used the macOS or Windows commands yet.

## Connecting to the robot

`conq` and the robot tests reach the robot in four ways, chosen with `--port` or `CONQ_PORT`. None needs anything installed beyond `conq`.

| Link | `--port` | Upload-Cam switch | Notes |
|---|---|---|---|
| The robot's USB cable | `COM3`, `/dev/ttyUSB0` | Upload | Restarts the robot when opened. The cable is 20 cm, so no floor tests |
| The robot's own Wi-Fi network | `tcp:192.168.4.1:100` | Cam | The computer joins the robot's network. Tests that check power-on are skipped |
| Our own firmware on the camera board | `board` | Cam | Over your own Wi-Fi, for the paired computer only. Simulated, not yet run on the robot ([camera board](../firmware/camera/README.md#the-robot-through-the-board)) |
| The Wi-Fi dongle | its USB port | Cam | Parked: it hangs ([dongle](../firmware/dongle/README.md)) |

Over the robot's network, `conq` talks to the stock camera board's port 100 ([camera board](hardware/camera-board.md)): it answers the board's heartbeat each second and, after 3.5 s without a message from the board, reports the link lost and opens it again every 2 s, as the dongle does. First used on the robot on 2026-11-18 ([#63](https://github.com/pablot30/open-conqueror/issues/63)), and for the floor tests of the [increment 2 test report](test-reports/2026-11-20-increment-2/README.md).

### Joining the robot's network

The robot's network is named `ELEGOO-` plus a chip ID, has no password, and gives no internet. To stay online, for example so an agent can keep working during a test, give the computer a second link, such as iPhone USB tethering (Personal Hotspot, then plug in the cable) or Ethernet, and make it the one used for the internet.

**The robot's network is open** until our camera firmware gives it a password (stage 3): anyone nearby can join it, and then reach your computer as well as the robot. Before joining, turn the computer's firewall on and switch off sharing you don't need (files, screen, internet sharing). The firewall only blocks connections *to* the computer, so `conq`, which connects out to the robot, works the same with it on. On macOS that's System Settings, Network, Firewall, and General, Sharing; on Windows, choose the Public profile when asked; on Linux, your distro's firewall (for example `ufw enable`). Leave the network when the test is over.

1. Switch the robot on, with the Upload-Cam switch on **Cam**.
2. Connect the second link first, and check the internet works.
3. Join the `ELEGOO-...` network:
   - **macOS:** pick it from the Wi-Fi menu. Then in System Settings, Network, the `...` menu, **Set Service Order**, drag iPhone USB or Ethernet above Wi-Fi. Otherwise macOS sends internet traffic to the robot, which has none.
   - **Linux (NetworkManager):** `nmcli device wifi connect ELEGOO-XXXXXX`, then `nmcli connection modify ELEGOO-XXXXXX ipv4.never-default yes ipv6.method disabled ipv4.ignore-auto-dns yes` and connect again, so the robot's network is never the route to the internet.
   - **Windows:** pick it from the Wi-Fi list, and answer "No" to finding other devices. Windows prefers a wired link or USB tethering over Wi-Fi for the internet by itself; iPhone USB tethering needs Apple's Apple Devices app for its driver.
4. Check both links: `ping 192.168.4.1` reaches the robot, and the internet goes through the second link: `route -n get 1.1.1.1` on macOS, `ip route get 1.1.1.1` on Linux, or `Find-NetRoute -RemoteIPAddress 1.1.1.1` in PowerShell names its interface, not Wi-Fi.
5. Run `conq status --port tcp:192.168.4.1:100`, or set `CONQ_PORT=tcp:192.168.4.1:100` once and leave `--port` out.

To go back, forget the `ELEGOO-...` network, and on macOS put Wi-Fi back at the top of the service order if you want it there.

### Keeping every test run

`conq test` writes each run to `build/robot-tests/<time>/`, which nothing keeps. Name an archive folder outside the repo once, and `conq test` copies every run there when it ends, as `<time>/`: passed, failed or incomplete, and also after Ctrl+C or an error. It never overwrites: a name that's taken gets `-2`, `-3` and so on. If the copy fails, `conq test` warns and the run stays in `build/`. If no folder is set, it prints a one-line hint. The readable output names the copy, and `--json` gives it as `archive`. Logs may hold personal data, such as network names, so pick a folder outside the repo that isn't shared.

Create a file named `conq.local.ini` at the repo's root. It works the same on macOS, Linux and Windows, Git ignores it, and nothing outside the repo changes:

```ini
[conq]
archive = ../conq-runs
```

A relative path starts at the repo's root; a full path or `~/conq-runs` works too. The environment variable `CONQ_ARCHIVE` wins over the file, for a single run or another folder.

To stop, delete the file. The archive folder is yours: delete it when you no longer want the runs.

## Replaying a recording

`conq replay` turns a recording into one web page and opens it in your browser, with every signal on one timeline (D9): motor power, heading, turn rate, distance, line sensors, battery and frame time, with the commands sent, the robot's state, its faults and the test's steps and checks. It needs no robot, no internet and nothing installed beyond `conq`.

```
conq replay                                          the latest run, a test or a live view
conq replay docs/test-reports/2026-11-20-increment-2  a run folder: every recording in it
conq replay build/robot-tests/<time>/logs/stops.jsonl one recording
conq replay RUN_A RUN_B                              two runs, or two recordings, on the same charts
```

The page is a single file, `build/replay/<run>.html`, or wherever `--out` says. It holds the run's data, so treat it like the logs before sharing it.

Times are when the computer received each message. In the increment 2 recordings that is within 0.1 s of the robot's own clock. The page shows a gap where there was no valid value for 2.5 s or more, or where the robot marked the value as not valid. The battery's mark comes only once a second since protocol 8, so its gaps can start and end up to a second late.

The page also shows the modes whose firmware still waits for its robot test: obstacle avoidance, follow, the self-check and the no-floor stop (protocols 11 to 14). While such a mode runs, the distance chart shows the last ping beside the median that the mode uses. A ping that stops being valid can show for up to a second longer.

**Comparing two runs** shows what a change did. The first run, A, is drawn with solid lines, and the second, B, with dashed ones. Run folders are matched by test name, and the page lists the tests that only one of them has. It lines both up at the first test step they share, or else at the first drive command. You can pick another moment, or move B by hand. Later steps can still drift apart when a test waits for a person, so line up again at the step you care about.

For other tools, `--csv FOLDER` also writes each recording as a CSV file, with the time in seconds in the first column and one column per signal. A cell is empty when that signal had no new value at that moment.

## Watching the robot live

`conq live` shows the robot's telemetry in your browser as it arrives, on the same page as `conq replay` (D7, D9). It only watches: it asks the robot its version, keeps the connection alive, and sends a stop when it ends, as every `conq` command does. Ctrl+C ends it.

```
conq live --port tcp:192.168.4.1   the robot, over its own Wi-Fi network
conq live --follow                 a test that another conq is running, without connecting to the robot
conq live --follow run.jsonl       any recording that is being written
```

- **One program at a time holds the robot's connection,** so use `--follow` to watch a `conq test`. Over USB, connecting restarts the robot.
- **Every session is recorded** in `build/live/<time>/`, and `conq replay` opens it. The runs aren't copied to the archive folder. It ends by itself when the recording is nearly 100 MB, the most that `conq replay` opens: many hours.
- **The page follows the newest data.** Click a chart to stop at a moment, and use "Back to live" to go on. When messages stop coming, it says for how long.
- **Only this computer can open the page.** `conq` serves it on 127.0.0.1, on a free port, while the command runs.

For scripts and agents, `--seconds N --json` watches for that long and prints where the recording is, without opening a browser.

It has been tested against a simulated robot and published recordings, not yet with the real robot.

## Planned

Nothing yet.
