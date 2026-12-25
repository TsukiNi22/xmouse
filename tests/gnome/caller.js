/*
*
* Edition:
*  25/12/2026 by Tsukini
*
* File Name:
*  caller.js
*
* File Description:
*  Test of the programs the GNOME extension answers to (gjs -m tests/gnome/caller.js)
*
*/

import GLib from "gi://GLib";
import System from "system";

import {installedPaths, isCaller} from "../../gnome-extension/xmouse@tsukini22.github.io/caller.js";

let failures = 0;

function expect(value, what) {
    if (value) return;
    printerr(`FAILED: ${what}`);
    ++failures;
}

const root = GLib.dir_make_tmp("xmouse-caller-XXXXXX");
const directory = `${root}/share/gnome-shell/extensions/xmouse@test`;
const self = GLib.file_read_link("/proc/self/exe");
const pid = new TextDecoder().decode(GLib.file_get_contents("/proc/self/stat")[1]).split(" ")[0];

GLib.mkdir_with_parents(directory, 0o700);
expect(installedPaths(directory).includes(`${root}/bin/xmouse`), "the bin of the prefix");
expect(installedPaths(directory).includes("/usr/bin/xmouse"), "the system place");
expect(!installedPaths("/somewhere/else").some((path) => path.startsWith("/somewhere")), "no prefix outside share");

GLib.file_set_contents(`${directory}/caller`, "/opt/own/bin/xmouse\nrelative/xmouse\n");
expect(installedPaths(directory).includes("/opt/own/bin/xmouse"), "the caller file");
expect(!installedPaths(directory).includes("relative/xmouse"), "absolute paths only");

expect(isCaller(pid, [self]), "the program at an allowed path");
expect(!isCaller(pid, [`${root}/bin/${GLib.path_get_basename(self)}`]), "the same name elsewhere");
expect(!isCaller(0, [self]), "no process");

for (const path of [`${directory}/caller`, directory, `${root}/share/gnome-shell/extensions`, `${root}/share/gnome-shell`, `${root}/share`, root])
    GLib.remove(path);
if (failures) System.exit(1);
print("caller: ok");
