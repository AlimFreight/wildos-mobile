pragma Singleton
import QtQuick
import WildSettings.Backend

// Backups with restic: encrypted, deduplicated, to a place the person owns
// (a USB drive, their own computer over SFTP, or a WebDAV folder through
// rclone). Never to anything Wild OS runs. The repository password is kept
// in the keyring; without it nobody, Wild OS included, can read a backup.
// Settings in ~/.config/wildos/backup.conf.
QtObject {
    id: backup

    property IniFile conf: IniFile { name: "backup" }
    readonly property var passwordKey: ({ application: "org.wildos.Settings", purpose: "backup" })
    readonly property var webdavKey: ({ application: "org.wildos.Settings", purpose: "backup-webdav" })
    readonly property string sshKey: Sys.home() + "/.ssh/wildos-backup"

    property string busy: ""          // "", "backup", "restore", "list", "mount"
    property string error: ""
    property var snapshots: []
    property string mountPoint: ""

    readonly property string kind: conf.revision >= 0 ? String(conf.value("target/kind", "")) : ""
    readonly property bool configured: kind.length > 0 && hasPassword
    readonly property bool hasPassword: conf.revision >= 0 && conf.boolValue("passwordSet", false)
    readonly property bool hasRclone: Sys.has("rclone")
    readonly property bool hasRestic: Sys.has("restic")

    readonly property string targetName: {
        if (conf.revision < 0) return ""
        if (kind === "drive") return String(conf.value("drive/label", qsTr("USB drive")))
        if (kind === "sftp") return String(conf.value("sftp/user", "")) + "@" + String(conf.value("sftp/host", ""))
        if (kind === "webdav") return String(conf.value("webdav/url", ""))
        return ""
    }
    readonly property string lastText: {
        if (conf.revision < 0) return ""
        const t = String(conf.value("last/time", ""))
        if (t.length === 0) return qsTr("No backup yet")
        return qsTr("Last backup %1").arg(new Date(t).toLocaleString(Qt.locale(), Locale.ShortFormat))
    }

    // The folders that are not worth a copy: caches, the trash, and app
    // bundles the Store can download again.
    readonly property var excludes: [Sys.home() + "/.cache", Sys.dataDir() + "/Trash", Sys.dataDir() + "/wildos/apps",
                                     Sys.home() + "/.local/state/wireplumber"]

    function env() {
        return { RESTIC_PASSWORD: Secrets.lookup(passwordKey), RESTIC_PROGRESS_FPS: "0.2" }
    }

    // The restic repository and its extra options, or null when the target
    // is not reachable yet (a drive not plugged in).
    function repo() {
        if (kind === "drive") {
            return mountPoint.length > 0 ? { r: mountPoint + "/WildOS-backup", o: [] } : null
        }
        if (kind === "sftp") {
            const user = String(conf.value("sftp/user", "")), host = String(conf.value("sftp/host", ""))
            const port = String(conf.value("sftp/port", "22"))
            const path = String(conf.value("sftp/path", "WildOS-backup"))
            const ssh = "ssh " + user + "@" + host + " -p " + port + " -i " + sshKey +
                        " -o BatchMode=yes -o StrictHostKeyChecking=accept-new -s sftp"
            return { r: "sftp:" + user + "@" + host + ":" + path, o: ["-o", "sftp.command=" + ssh] }
        }
        if (kind === "webdav") {
            const url = String(conf.value("webdav/url", "")), user = String(conf.value("webdav/user", ""))
            const pass = String(conf.value("webdav/obscured", ""))
            return { r: "rclone::webdav,url='" + url + "',vendor=other,user='" + user + "',pass='" + pass + "':WildOS-backup", o: [] }
        }
        return null
    }

    // Finds the chosen drive by its filesystem UUID and mounts it through
    // udisks if it is not mounted yet; then calls done(ok).
    function reach(done) {
        if (kind !== "drive") { done(true); return }
        const uuid = String(conf.value("drive/uuid", ""))
        busy = busy.length > 0 ? busy : "mount"
        Sys.start("lsblk", ["-J", "-o", "PATH,UUID,MOUNTPOINT"], r => {
            let dev = null
            try {
                const walk = list => { for (const d of list || []) { if (d.uuid === uuid) dev = d; walk(d.children) } }
                walk(JSON.parse(r.out).blockdevices)
            } catch (e) {}
            if (!dev) {
                if (busy === "mount") busy = ""
                error = qsTr("Plug in %1 to use it.").arg(targetName)
                done(false)
                return
            }
            if (dev.mountpoint) {
                mountPoint = dev.mountpoint
                if (busy === "mount") busy = ""
                done(true)
                return
            }
            Sys.start("udisksctl", ["mount", "-b", dev.path, "--no-user-interaction"], m => {
                if (busy === "mount") busy = ""
                const mm = m.out.match(/ at (.+?)\.?\s*$/)
                if (m.code !== 0 || !mm) {
                    error = qsTr("Could not open the drive: %1").arg(m.err.trim())
                    done(false)
                    return
                }
                mountPoint = mm[1]
                done(true)
            })
        })
    }

    function restic(args, done) {
        const rp = repo()
        if (!rp) { done({ code: -1, out: "", err: qsTr("The backup place is not reachable.") }); return }
        Sys.start("restic", ["-r", rp.r].concat(rp.o, args), done, env())
    }

    function message(r) {
        const e = (r.err || "").trim()
        if (/wrong password|no key found/i.test(e)) return qsTr("The backup password does not open this backup.")
        if (/Permission denied|publickey/i.test(e)) return qsTr("The computer refused the phone's key. Add the key shown under Where to its authorized_keys.")
        if (/Could not resolve|Connection refused|timed out|No route/i.test(e)) return qsTr("Could not reach the computer. Check it is on and on the same network.")
        if (/no space left/i.test(e)) return qsTr("The backup place is full.")
        return e.split("\n").filter(l => l.trim().length > 0).slice(-1)[0] || qsTr("Something went wrong.")
    }

    function listSnapshots() {
        if (!configured || busy.length > 0) return
        error = ""
        reach(ok => {
            if (!ok) return
            busy = "list"
            restic(["snapshots", "--json", "--tag", "wildos"], r => {
                busy = ""
                if (r.code !== 0) {
                    snapshots = []
                    if (!/does not exist|Is there a repository|unable to open config/i.test(r.err)) error = message(r)
                    return
                }
                try {
                    snapshots = (JSON.parse(r.out) || []).map(s => ({ id: s.short_id || s.id.slice(0, 8), full: s.id, time: s.time,
                        size: s.summary ? s.summary.total_bytes_processed : 0 })).reverse()
                } catch (e) { snapshots = [] }
            })
        })
    }

    function backupNow() {
        if (!configured || busy.length > 0) return
        error = ""
        reach(ok => {
            if (!ok) return
            busy = "backup"
            const run = () => {
                const args = ["backup", "--tag", "wildos", "--host", "wildos-phone", "--exclude-caches"]
                for (const x of excludes) args.push("--exclude", x)
                args.push(Sys.home())
                restic(args, r => {
                    busy = ""
                    // 3: some files could not be read; the rest is saved.
                    if (r.code === 0 || r.code === 3) {
                        conf.setValue("last/time", new Date().toISOString())
                        listSnapshots()
                    } else {
                        error = message(r)
                    }
                })
            }
            restic(["cat", "config"], c => {
                if (c.code === 0) { run(); return }
                restic(["init"], i => {
                    if (i.code === 0) run()
                    else { busy = ""; error = message(i) }
                })
            })
        })
    }

    // Puts every file of a backup back where it was in the home folder.
    function restore(id, done) {
        if (busy.length > 0) return
        error = ""
        reach(ok => {
            if (!ok) return
            busy = "restore"
            restic(["restore", id, "--target", "/"], r => {
                busy = ""
                if (r.code !== 0) error = message(r)
                if (done) done(r.code === 0)
            })
        })
    }

    function setPassword(pw) {
        const old = hasPassword ? Secrets.lookup(passwordKey) : ""
        const store = () => {
            Secrets.store(qsTr("Backup password"), passwordKey, pw)
            conf.setValue("passwordSet", true)
        }
        // An existing backup gets the new password as a second key, then
        // the old key is removed, so the backup stays readable throughout.
        if (old.length > 0 && kind.length > 0 && old !== pw) {
            const file = Sys.runtimeDir() + "/wild-settings-newpw"
            Sys.writeFile(file, pw, true)
            busy = "list"
            reach(ok => {
                if (!ok) { Sys.removeFile(file); busy = ""; store(); return }
                restic(["key", "passwd", "--new-password-file", file], r => {
                    Sys.removeFile(file)
                    busy = ""
                    if (r.code === 0 || /Is there a repository|does not exist/i.test(r.err)) store()
                    else error = message(r)
                })
            })
            return
        }
        store()
    }

    function ensureSshKey(done) {
        if (Sys.exists(sshKey + ".pub")) { done(Sys.readFile(sshKey + ".pub").trim()); return }
        Sys.start("sh", ["-c", "mkdir -p \"$HOME/.ssh\" && chmod 700 \"$HOME/.ssh\""], () =>
            Sys.start("ssh-keygen", ["-q", "-t", "ed25519", "-N", "", "-C", "wildos-phone-backup", "-f", sshKey],
                      () => done(Sys.readFile(sshKey + ".pub").trim())))
    }
}
