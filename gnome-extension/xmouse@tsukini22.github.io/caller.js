/*
*
* Edition:
*  25/12/2026 by Tsukini
*
* File Name:
*  caller.js
*
* File Description:
*  The programs the extension answers to: xmouse at its installed places
*
*/

import Gio from "gi://Gio";
import GLib from "gi://GLib";

const SYSTEM_PATHS = ["/usr/bin/xmouse", "/usr/local/bin/xmouse"]; // packages and cmake --install
const EXTENSIONS = "/share/gnome-shell/extensions/"; // of the prefix the extension is installed in

// Allowed programs of an extension installed in "directory": system places, the bin of its prefix, the "caller" file
export function installedPaths(directory) {
    const paths = [...SYSTEM_PATHS];
    const at = directory.indexOf(EXTENSIONS);

    if (at >= 0) paths.push(`${directory.slice(0, at)}/bin/xmouse`);
    try {
        const [, content] = GLib.file_get_contents(`${directory}/caller`); // written by scripts/install.sh
        paths.push(...new TextDecoder().decode(content).split("\n").filter((line) => line.startsWith("/")));
    } catch (e) {
        // no prefix of its own
    }
    return paths;
}

// Device and inode, "" when there is no file (a symlinked home gives the same file under two paths)
function fileId(path) {
    try {
        const info = Gio.File.new_for_path(path).query_info("unix::device,unix::inode", Gio.FileQueryInfoFlags.NONE, null);
        return `${info.get_attribute_uint32("unix::device")}:${info.get_attribute_uint64("unix::inode")}`;
    } catch (e) {
        return "";
    }
}

// Is the process "pid" one of these programs
export function isCaller(pid, paths) {
    if (!pid) return false;
    try {
        const exe = GLib.file_read_link(`/proc/${pid}/exe`).replace(/ \(deleted\)$/, ""); // an updated binary still runs
        const id = fileId(`/proc/${pid}/exe`);
        return paths.some((path) => path === exe || (id !== "" && fileId(path) === id));
    } catch (e) {
        return false;
    }
}
