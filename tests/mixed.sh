#!/bin/bash
set -eu
# Apply a TEMPORARY layout only in the isolated test bus.
test -f "$HOME/shell.log"
grep -q 'Added virtual monitor Meta-1' "$HOME/shell.log"
dc() {
    gdbus call --session --dest org.gnome.Mutter.DisplayConfig --object-path /org/gnome/Mutter/DisplayConfig --method "org.gnome.Mutter.DisplayConfig.$@"
}
serial=$(dc GetCurrentState | cut -d' ' -f2 | tr -d ,)
dc ApplyMonitorsConfig "$serial" 1 "[(0, 0, 1.25, 0, true, [('Meta-1','2560x1440@60.000',{})]), (2048, 0, 1.6666666269302368, 0, false, [('Meta-0','1920x1080@60.000',{})])]" "{}"
dc GetCurrentState
