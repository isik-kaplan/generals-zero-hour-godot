extends Node
# Updates from our releases on GitHub, only after a click in the main menu.
# Each release has Coldwake-update.txt: the signature in the first line (RSA, SHA-256, base64), then the list it covers, as JSON:
# {"program": "Coldwake", "version": "0.4.0", "notes": "...", "files": {"windows": {"name": "...", "size": 1, "sha256": "..."}, "macos": ..., "linux": ...}}
# Nothing of a download is used before the signature, version, size and checksum are right. The list is made by ci/sign-update.sh.
#
# How the program is replaced: everything happens in a folder "Coldwake-update" beside the program's own, on the same disk.
# new/ is unpacked there. The old version goes to old/ and stays until the new one has shown its menu for a while; if it never does,
# a small script (HELPER) puts the old one back, on Windows also at the next login, should the power fail.
const KEY := "-----BEGIN PUBLIC KEY-----\nMIIBojANBgkqhkiG9w0BAQEFAAOCAY8AMIIBigKCAYEAtTT6Upjbf/xzZkTreAL/\nZWhQ/0MOHgpyLCj87T2gdxlOQNL6MtgzB8wyj2ZltPcK+uWyVpvt5PlD/MzDbBzq\nyVbFc/EZj3xSLf2R8er2sU4kh0XAlwjaa7jXvxe3peJ/OWdKyaexb+307js/W3dM\nluTqV2rSYcGeunD5t+EPaUHdcDWcCYR8gV55/vetEti9K4guy2TGtHJs7p6HRc4H\ntpC72S61TsuAJce5yM3IipdfyCywEqXJjv7dOl3IJ4PfAdGVMHFDqcv9x1W+i9NC\nF+QZ2Tzy0ZYeEmlQABm5FyRiuYF+deLSG7gOQiJ4PtRcqZ3XLXiEDyiAtML5yRA3\nDH/8hSBCTJfkI3fTfipYuKBuC8onIOeNfM3tRmEomhPyD+1kLTiNlg0Oa+CNEoY3\nD0oZC7wqAmfgT0b9AavqmEgNvuGS+tKKNQIUFZ1/6KKpiWTD/FXPXw0P6Q9AdFeL\nDQeI9d7MHLy7uV5urVOSxrhIcSaO9yWPhGrQXUrphzz9AgMBAAE=\n-----END PUBLIC KEY-----\n" # our public key, PEM. Without it this build knows no updates.
const RELEASES := "https://github.com/isik-kaplan/generals-zero-hour-godot/releases"
const SYSTEMS := {"Windows": ["windows", "Coldwake", "Coldwake.exe"], "macOS": ["macos", "Coldwake.app", "Contents/MacOS/Coldwake"], "Linux": ["linux", "Coldwake", "Coldwake.x86_64"]}
const LIST_LIMIT := 65536
const RUN_ONCE := "HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce"
const UNINSTALL := "HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Coldwake_is1"

var app: Node
var box: CanvasLayer
var version: String = ProjectSettings.get_setting("application/config/version", "")
var system: String = OS.get_name()
var found := {}      # the newer release: version, notes, name, size, sha256
var state := ""      # what the last look said
var prepared := ""   # the unpacked new version, once the player wants it
var cancelled := false
var settings := ConfigFile.new()
# What gets replaced: the program's folder, or the Mac's app. Found once at the start: after the exchange the system names the new place of the old program.
var place := OS.get_executable_path().get_base_dir().get_base_dir().get_base_dir() if OS.get_name() == "macOS" else OS.get_executable_path().get_base_dir()
var work := place.get_base_dir().path_join("Coldwake-update")

func _ready() -> void:
	if KEY.is_empty() or not OS.has_feature("template") or not SYSTEMS.has(system):
		return
	settings.load("user://updates.cfg")
	box.check.text = "Look for updates when the game starts"
	box.check.button_pressed = settings.get_value("updates", "look", true)
	box.check.toggled.connect(func(on: bool) -> void:
		settings.set_value("updates", "look", on)
		settings.save("user://updates.cfg"))
	box.button.pressed.connect(open)
	box.button.text = "Updates"
	if DirAccess.dir_exists_absolute(work.path_join("old")):
		get_tree().create_timer(30).timeout.connect(works)
	else:
		remove(work) # an update that was broken off
	if app.options.has("update-failed"):
		state = "The update could not be completed. You still have the version before."
		while not box.in_menu:
			await get_tree().process_frame
		open()
	elif box.check.button_pressed and not app.options.has("script"):
		await look()

# The new version runs: the old one can go. Called half a minute after the start, or when the player ends the game earlier.
func works() -> void:
	if KEY.is_empty() or app.taken == 0 or not DirAccess.dir_exists_absolute(work.path_join("old")):
		return
	remove(work)
	if system == "Windows":
		OS.execute("reg", ["delete", RUN_ONCE, "/v", "ColdwakeUpdate", "/f"])
		if OS.execute("reg", ["query", UNINSTALL]) == 0 and FileAccess.file_exists(place.get_base_dir().path_join("unins000.exe")):
			OS.execute("reg", ["add", UNINSTALL, "/v", "DisplayVersion", "/d", version, "/f"])

func remove(folder: String) -> void: # the system's own command, which does not follow links into other folders
	if not DirAccess.dir_exists_absolute(folder):
		return
	if system == "Windows":
		OS.execute("cmd.exe", ["/d", "/c", "rmdir", "/s", "/q", folder.replace("/", "\\")])
	else:
		OS.execute("/bin/rm", ["-rf", folder])

static func numbers(v: String) -> Array:
	var m := RegEx.create_from_string("^(\\d{1,4})\\.(\\d{1,4})\\.(\\d{1,4})$").search(v)
	return [int(m.get_string(1)), int(m.get_string(2)), int(m.get_string(3))] if m else []

# The entry for this system if everything about the list is right; otherwise {problem = why not}.
func read_list(raw: PackedByteArray) -> Dictionary:
	var end := raw.find(10)
	if end < 1:
		return {problem = "The list of the release is damaged."}
	var signed := raw.slice(end + 1)
	var sum := HashingContext.new()
	sum.start(HashingContext.HASH_SHA256)
	sum.update(signed)
	var key := CryptoKey.new()
	var signature := Marshalls.base64_to_raw(raw.slice(0, end).get_string_from_ascii())
	if key.load_from_string(KEY, true) != OK or signature.is_empty() or not Crypto.new().verify(HashingContext.HASH_SHA256, sum.finish(), signature, key):
		return {problem = "The list of the release is not signed by Coldwake. Nothing was used from it."}
	var list: Variant = JSON.parse_string(signed.get_string_from_utf8())
	if not list is Dictionary or list.get("program") != "Coldwake" or not list.get("version") is String or not list.get("files") is Dictionary:
		return {problem = "The list of the release is damaged."}
	var there := numbers(list.version)
	if there.is_empty() or there <= numbers(version):
		return {problem = "You have the newest version."}
	var file: Variant = list.files.get(SYSTEMS[system][0])
	if not file is Dictionary or RegEx.create_from_string("^Coldwake-[A-Za-z0-9.]{1,40}$").search(str(file.get("name"))) == null or not file.get("size") is float or file.size < 1 or file.size > 2e9 or str(file.get("sha256")).length() != 64:
		return {problem = "The new version %s is not there for this system yet." % list.version}
	return {version = list.version, notes = str(list.get("notes", "")).left(1500), name = file.name, size = int(file.size), sha256 = file.sha256}

func request(limit: int) -> HTTPRequest:
	var r := HTTPRequest.new()
	r.use_threads = true
	r.accept_gzip = false
	r.body_size_limit = limit
	add_child(r)
	return r

# Tells the server the program and its version, nothing else.
func headers() -> PackedStringArray:
	return PackedStringArray(["User-Agent: Coldwake/" + version])

func look() -> void:
	found = {}
	var r := request(LIST_LIMIT)
	r.timeout = 20
	r.request(RELEASES + "/latest/download/Coldwake-update.txt", headers())
	var answer: Array = await r.request_completed # result, code, headers, body
	r.queue_free()
	if answer[0] != HTTPRequest.RESULT_SUCCESS or answer[1] not in [200, 404]:
		state = "The list of releases cannot be reached."
	elif answer[1] == 404:
		state = "You have the newest version." # a release is not signed yet
	else:
		var list := read_list(answer[3])
		state = list.get("problem", "")
		if state.is_empty():
			found = list
	print("APP updates: ", "version %s is there" % found.version if found else state)
	box.button.text = "Update to " + found.version if found else "Updates"

func open() -> void:
	while box.in_menu:
		if found.is_empty():
			if await box.ask("Coldwake " + version, state if state else "Updates come from github.com/isik-kaplan/generals-zero-hour-godot.", ["Look for updates", "Close"], true) != 0:
				return
			box.tell("Coldwake " + version, "Looking for updates...", [])
			await look()
			continue
		if await box.ask("Coldwake %s is available" % found.version, "You have %s. Everybody in an online match needs the same version.\n\n%s" % [version, found.notes], ["Install and start again", "Later"], true) != 0:
			return
		var problem := await install()
		if cancelled:
			remove(work)
			box.panel.visible = false
			return
		if problem.is_empty():
			app.leave()
			return
		print("APP update: ", problem)
		remove(work)
		match await box.ask("The update was not installed", problem + "\n\nYour version is unchanged.", ["Try again", "Open the download page", "Close"]):
			1:
				OS.shell_open(RELEASES + "/latest")
				return
			2:
				return

# Why this copy of the program cannot be replaced, or nothing.
func obstacle() -> String:
	if system == "macOS":
		if "/AppTranslocation/" in place:
			return "macOS runs this copy from a temporary place. Move Coldwake to the Applications folder with the Finder, and start it there."
		if place.begins_with("/Volumes/") and not DirAccess.dir_exists_absolute(work) and DirAccess.make_dir_absolute(work) != OK:
			return "Coldwake runs from the disk image. Drag it to the Applications folder, and start it there."
	else: # the whole folder is replaced, so it must hold nothing but the program
		var known := FileAccess.get_file_as_string(place.path_join("files.txt")).replace("\r", "").split("\n", false)
		var folder := DirAccess.open(place)
		if folder == null:
			return "The program's folder cannot be read."
		folder.include_hidden = true
		for f in folder.get_files() + folder.get_directories():
			if f not in known:
				return "The program's folder also holds \"%s\", which does not belong to Coldwake. Move it elsewhere first, or unpack the new version by hand." % f
	if not DirAccess.dir_exists_absolute(work) and DirAccess.make_dir_absolute(work) != OK:
		return "Nothing can be written beside the program's folder, %s." % place
	if DirAccess.open(work).get_space_left() < found.size * 6:
		return "There is not enough room on the disk: %d MB are needed." % (found.size * 6 / 1000000)
	return ""

# Downloads, checks and unpacks. The running version is not touched yet.
func install() -> String:
	cancelled = false
	prepared = ""
	remove(work)
	var problem := obstacle()
	if problem:
		return problem
	var package := work.path_join("package")
	var r := request(found.size)
	r.download_file = package
	var head: String = "Coldwake " + found.version
	box.tell(head, "Downloading %.0f MB..." % (found.size / 1e6), ["Cancel"], false, 0.0)
	var stop := func(_number: int) -> void:
		cancelled = true
		r.cancel_request()
		r.request_completed.emit(HTTPRequest.RESULT_REQUEST_FAILED, 0, PackedStringArray(), PackedByteArray())
	box.chosen.connect(stop, CONNECT_ONE_SHOT)
	var ticker := Timer.new()
	ticker.wait_time = 0.1
	ticker.timeout.connect(func() -> void: box.bar.value = 100.0 * r.get_downloaded_bytes() / found.size)
	add_child(ticker)
	ticker.start()
	var answer := [HTTPRequest.RESULT_CANT_CONNECT, 0]
	if r.request(RELEASES + "/download/v%s/%s" % [found.version, found.name], headers()) == OK:
		answer = await r.request_completed
	ticker.queue_free()
	if box.chosen.is_connected(stop):
		box.chosen.disconnect(stop)
	r.queue_free()
	if cancelled:
		return "cancelled"
	box.tell(head, "Checking and unpacking...", [])
	if answer[0] in [HTTPRequest.RESULT_DOWNLOAD_FILE_CANT_OPEN, HTTPRequest.RESULT_DOWNLOAD_FILE_WRITE_ERROR]:
		return "The download could not be written. Is the disk full?"
	if answer[0] == HTTPRequest.RESULT_BODY_SIZE_LIMIT_EXCEEDED:
		return "The download is not the file that Coldwake signed. It was thrown away."
	if answer[0] != HTTPRequest.RESULT_SUCCESS or answer[1] != 200:
		return "The download broke off."
	var thread := Thread.new() # the menu goes on meanwhile
	thread.start(unpack.bind(package))
	while thread.is_alive():
		await get_tree().process_frame
	return thread.wait_to_finish()

func safe(name: String) -> bool:
	var top: String = SYSTEMS[system][1]
	return (name == top or name.begins_with(top + "/")) and not "\\" in name and not ":" in name and not ".." in name.split("/")

func unpack(package: String) -> String:
	var f := FileAccess.open(package, FileAccess.READ)
	if f == null or f.get_length() != found.size or FileAccess.get_sha256(package) != found.sha256:
		return "The download is not the file that Coldwake signed. It was thrown away."
	f.close()
	var into := work.path_join("new")
	DirAccess.make_dir_absolute(into)
	var names := PackedStringArray()
	var zip := ZIPReader.new()
	if system == "Linux":
		var out := []
		OS.execute("tar", ["-tzf", package], out)
		names = "".join(out).split("\n", false)
	elif zip.open(package) == OK:
		names = zip.get_files()
	if names.is_empty():
		return "The download cannot be unpacked."
	for n in names:
		if not safe(n):
			return "The download holds a file for another folder. It was thrown away."
	var full := "The new version could not be written. Is the disk full?"
	if system == "Linux":
		if OS.execute("tar", ["-xzf", package, "-C", into]) != 0:
			return full
	elif system == "macOS": # keeps the rights and the signature
		zip.close()
		if OS.execute("/usr/bin/ditto", ["-x", "-k", package, into]) != 0:
			return full
		if OS.execute("/usr/bin/codesign", ["--verify", "--deep", into.path_join("Coldwake.app")]) != 0:
			return "The new version is damaged."
	else:
		for n in names:
			var to := into.path_join(n)
			if n.ends_with("/"):
				DirAccess.make_dir_recursive_absolute(to)
				continue
			DirAccess.make_dir_recursive_absolute(to.get_base_dir())
			var data := zip.read_file(n)
			var w := FileAccess.open(to, FileAccess.WRITE)
			if w == null or not w.store_buffer(data):
				return full
			w.close()
			if w.get_error() != OK and w.get_error() != ERR_FILE_EOF or FileAccess.get_sha256(to) != sha256(data):
				return full
		zip.close()
	var fresh: String = into.path_join(SYSTEMS[system][1])
	if not FileAccess.file_exists(fresh.path_join(SYSTEMS[system][2])):
		return "The download is not complete."
	DirAccess.remove_absolute(package)
	if system != "Windows":
		OS.execute("sync", []) # on the disk before anything is replaced
	prepared = fresh
	return ""

func sha256(data: PackedByteArray) -> String:
	var sum := HashingContext.new()
	sum.start(HashingContext.HASH_SHA256)
	if not data.is_empty():
		sum.update(data)
	return sum.finish().hex_encode()

# The very last thing before the program ends.
func replace() -> void:
	if prepared.is_empty():
		works()
		return
	var script := OS.get_user_data_dir().path_join("update.cmd" if system == "Windows" else "update.sh")
	var f := FileAccess.open(script, FileAccess.WRITE)
	if f == null:
		return
	var exe: String = SYSTEMS[system][2]
	if system == "Windows":
		f.store_string(HELPER_WINDOWS.replace("\n", "\r\n") % [batch(place), batch(work), batch(prepared), exe])
		f.close()
		OS.create_process(script.replace("/", "\\"), [])
		return
	f.store_string(HELPER_UNIX)
	f.close()
	if app.app.swap_folders(prepared, place): # in one step: there is a whole program at any moment
		DirAccess.rename_absolute(prepared, work.path_join("old"))
	OS.create_process("/bin/sh", [script, place, work, prepared, exe, str(OS.get_process_id())])

func batch(path: String) -> String:
	return path.replace("/", "\\").replace("%", "%%")

# "back" as its word: only put the old version back, if the new one has not shown that it works.
const HELPER_WINDOWS := """@echo off
chcp 65001 >nul
set "PATH=%%SystemRoot%%\\System32"
cd /d "%%SystemRoot%%"
set "PLACE=%s"
set "WORK=%s"
set "NEW=%s"
set "EXE=%s"
if "%%1"=="back" goto back
rem Should the power fail before the new version has shown that it works, the old one is put back at the next login.
reg add HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce /v ColdwakeUpdate /d "cmd.exe /d /c \\\"\\\"%%~f0\\\" back\\\"" /f >nul
set N=0
:take
move "%%PLACE%%" "%%WORK%%\\old" >nul 2>nul && goto put
set /a N+=1
if %%N%% lss 20 (ping -n 2 127.0.0.1 >nul & goto take)
reg delete HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce /v ColdwakeUpdate /f >nul 2>nul
start "" "%%PLACE%%\\%%EXE%%" -- update-failed
exit
:put
move "%%NEW%%" "%%PLACE%%" >nul 2>nul || goto back
start "" /wait "%%PLACE%%\\%%EXE%%"
:back
if not exist "%%WORK%%\\old\\%%EXE%%" exit
set N=0
:away
if exist "%%PLACE%%" move "%%PLACE%%" "%%WORK%%\\bad" >nul 2>nul
set /a N+=1
if exist "%%PLACE%%" if %%N%% lss 20 (ping -n 2 127.0.0.1 >nul & goto away)
if exist "%%PLACE%%" exit
move "%%WORK%%\\old" "%%PLACE%%" >nul 2>nul || exit
reg delete HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce /v ColdwakeUpdate /f >nul 2>nul
if not "%%1"=="back" start "" "%%PLACE%%\\%%EXE%%" -- update-failed
exit
"""

const HELPER_UNIX := """# place, work, new, program, number of the game that ends
cd /
run() { if [ -d "$1/Contents" ]; then shift; open -n -W "$PLACE" --args "$@"; else shift; "$PLACE/$EXE" "$@"; fi; }
PLACE=$1 WORK=$2 NEW=$3 EXE=$4
while kill -0 "$5" 2>/dev/null; do sleep 0.2; done
if [ ! -e "$WORK/old" ]; then # the system could not swap them in one step
	mv "$PLACE" "$WORK/old" && { mv "$NEW" "$PLACE" || mv "$WORK/old" "$PLACE"; }
	[ -e "$WORK/old" ] || { run "$PLACE" -- update-failed; exit; }
fi
run "$PLACE"
[ -e "$WORK/old" ] || exit 0
mv "$PLACE" "$WORK/bad"; mv "$WORK/old" "$PLACE"
run "$PLACE" -- update-failed
"""
