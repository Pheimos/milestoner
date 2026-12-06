# milestoner

Speedrun milestone tracker app made with Claude Code

A small desktop application that records times against named milestones. You start a session from a template (an ordered list of milestones), run a timer, and apply the current time to a milestone when you reach it. It was made for speedrunning games, but it knows nothing about what is measured: anything with an ordered list of points to reach works the same way.

It runs locally, for one user, with no network access. All data is kept in one SQLite file.

![The main window during a run](screenshots/main-window-session.png)

## Building

milestoner is a C++20 / Qt 6 Widgets application built with CMake and Ninja. It is developed and used on Arch Linux.

### Requirements

| Package | Provides |
|---|---|
| `gcc` | a C++20 compiler |
| `cmake` (3.25 or later) | the build |
| `ninja` | the build generator |
| `qt6-base` (6.8 or later) | Qt Core, Gui, Widgets, Sql (with the SQLite driver), DBus and Test |

On Arch Linux:

```sh
sudo pacman -S --needed gcc cmake ninja qt6-base
```

Nothing is downloaded during configuration, build or tests.

### Configure, build and test

Run these from the repository root:

```sh
# Configure (once, or after changing CMakeLists.txt)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug

# Build
cmake --build build

# Run all tests
ctest --test-dir build --output-on-failure

# Run one test, for example the timer tests
ctest --test-dir build -R tst_session_timer --output-on-failure
```

For an optimised build, configure with `-DCMAKE_BUILD_TYPE=Release` instead.

### Running

```sh
# With your real data
./build/milestoner

# With a throwaway database, for trying things out
./build/milestoner --database build/dev.sqlite
```

By default the data is stored in `~/.local/share/milestoner/milestoner.sqlite` (it follows `$XDG_DATA_HOME`). The directory and the file are created on the first start. `--database <path>` uses another file instead. The log is written to standard error.

The data is one file: to back it up, copy it while the application is closed.

## How it works

### Concepts

- **Template:** a name and an ordered list of milestones, in the order you reach them in the game.
- **Milestone:** a named point in a template.
- **Session:** one run against a template. It keeps its own elapsed time and the time recorded for each milestone.
- **Milestone time:** the timer's value at the moment you applied it to a milestone.

Times are shown as `d HH:mm:ss`, with seconds as the smallest unit. The day part appears only after 24 hours: `23:59:59` is followed by `1 00:00:00`.

There is no Save button anywhere: every change is written to the database as soon as it is made.

### Main window

After every start the main window holds a timer on its own. **Start**/**Stop** and **Reset** work, but its time is not stored and there is no milestone table:

![The main window without a loaded session](screenshots/main-window-empty.png)

The button at the top right opens **Templates and sessions**, where you pick or create a session. With a session loaded, the window shows the template and session names above the timer, and the session's milestones in a table on the right:

![The main window during a run](screenshots/main-window-session.png)

- **Start / Stop** runs and pauses the timer. Start continues from where it stopped.
- **Set** (or the **Space** key) writes the current time to the target milestone, which is highlighted in the table and named on the button. The target then moves to the next milestone without a time. Click a row to choose a different target. If the target already has a time, Set asks first.
- **Clear** removes a milestone's time: the small × on the row under the mouse or the selected row, or the **Delete** key. It does not ask, because Undo brings the time back.
- **Undo** (or **Ctrl+Z**) takes back the Sets and Clears made since the session was loaded, one step at a time.
- **Reset** asks for confirmation, then sets the timer to zero and clears all milestone times of the session. Undo does not go back past a Reset.
- **Difference** compares each time with the same milestone in the **best earlier session** of the template: the session created before this one with the lowest time on the template's last milestone. Green with `-` means faster, red with `+` means slower. It is worked out once, when the time is set, and stored with it. It is empty in a template's first session, or when the best earlier session has no time for that milestone.

The session's elapsed time is stored every 10 seconds while the timer runs, on every Stop, Set, Clear, Undo and Reset, and when the window closes.

### Templates and sessions

![Templates and sessions](screenshots/templates-and-sessions.png)

The left list holds the templates, the most recently used first. The search field filters them by any part of the name. The right list holds the sessions of the selected template, newest first, with their elapsed time and creation date. The buttons above each list act on its selected row; the same actions are in the right-click menu.

- **New session** asks for a name, creates the session and loads it into the main window, stopped at zero.
- **New template** asks for a name, then opens the template editor.
- **Edit** opens the template editor for the selected template.
- **Use** loads the selected session into the main window with its stored time and milestone times, stopped.
- **Delete** and **Delete all** remove templates or sessions after a confirmation. Deleting a template deletes all its sessions.
- **Double-clicking a session** opens a read-only view of its times:

![Session view](screenshots/session-view.png)

Names of templates, milestones and sessions are unique within their scope, and may contain letters, digits, spaces and `%`.

### Template editor

![Template editor](screenshots/template-editor.png)

- Add a milestone by typing its name in the field under the list and pressing **Enter** or **Add**.
- Rename a milestone by double-clicking it.
- Reorder milestones by dragging them by the handle on the left.
- Delete a milestone with the × on its row or the **Delete** key, after a confirmation. Its times are deleted from every session of the template.
- Milestone changes are stored immediately. The template's name is stored by **Close** (or Enter, Escape, or the window's close button).

Sessions keep no copy of the milestones: a milestone added later appears in older sessions with no time, and a removed milestone disappears from all of them.

### Light and dark

The application follows the desktop's light or dark preference (read from the freedesktop settings portal over D-Bus) and switches when the preference changes.

## Screenshots

The screenshots were made on Qt's offscreen platform with sample data. They show the plain Fusion style with a dark palette, and text labels where the desktop's icon theme would normally show icons. On a real desktop the application uses your Qt style, icon theme and colour scheme.
