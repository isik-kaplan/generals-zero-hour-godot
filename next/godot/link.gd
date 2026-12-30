extends Node
# Links of the form coldwake://join/<match id> and coldwake://replay/<match id>. Anything else is ignored. Nothing of a link becomes a path, a command or an option.
# The system starts the program once more for a link: with "--headless -- link <the link>" (Windows, Linux) or --uri="<the link>" (Mac).
# That second start leaves the link in the player's own folder, where a running game takes it within half a second.
signal opened(kind: String, id: String) # for the website's part, later
const FORM := "^coldwake://(join|replay)/([A-Za-z0-9]{1,64})/?$"
const PLACE := "user://link.txt"
var waiting := PackedStringArray() # kind and id, until the main menu is open
var app: Node

# The kind and the id, or nothing.
static func read(link: String) -> PackedStringArray:
	var form := RegEx.create_from_string(FORM)
	var m := form.search(link) if link.length() < 100 else null
	return PackedStringArray([m.get_string(1), m.get_string(2)]) if m else PackedStringArray()

# At the very start. True: this start was only for a link, and the program ends.
func handed_over() -> bool:
	var args := OS.get_cmdline_user_args()
	var only_link := not args.is_empty() and args[0] == "link" # then nothing else counts: a link with quotation marks may have brought more
	var link := args[1] if args.size() == 2 and args[0] in ["link", "open"] else ""
	for a in OS.get_cmdline_args():
		if args.is_empty() and a.begins_with("--uri="):
			link = a.trim_prefix("--uri=").trim_prefix("\"").trim_suffix("\"")
	waiting = read(link)
	if waiting.is_empty():
		return only_link
	link = "coldwake://%s/%s" % [waiting[0], waiting[1]]
	if args.size() == 2 and args[0] == "open": # the start below: nobody else is there
		return false
	var f := FileAccess.open(PLACE + ".new", FileAccess.WRITE)
	if f:
		f.store_string(link)
		f.close()
		DirAccess.rename_absolute(PLACE + ".new", PLACE)
		for i in 30:
			OS.delay_msec(100)
			if not FileAccess.file_exists(PLACE):
				return true
		if DirAccess.remove_absolute(PLACE) != OK: # taken at the last moment
			return true
	if only_link:
		OS.create_process(OS.get_executable_path(), ["--", "open", link])
	return only_link

func _ready() -> void:
	var timer := Timer.new()
	timer.wait_time = 0.5
	timer.timeout.connect(look)
	add_child(timer)
	timer.start()

func look() -> void:
	if FileAccess.file_exists(PLACE):
		var fresh := Time.get_unix_time_from_system() - FileAccess.get_modified_time(PLACE) < 10
		var link := FileAccess.get_file_as_string(PLACE).left(100)
		DirAccess.remove_absolute(PLACE)
		if fresh and read(link):
			waiting = read(link)
	if waiting and app.box.in_menu and not app.box.panel.visible: # never during a match
		var kind := waiting[0]
		var id := waiting[1]
		waiting.clear()
		get_window().grab_focus()
		opened.emit(kind, id)
		var what := "Join a match?" if kind == "join" else "Watch a replay?"
		if await app.box.ask(what, "A link was opened for the match %s. This version cannot open it by itself yet. Go to the online lobby?" % id, ["Online lobby", "No"]) == 0:
			app.app.input(8, 0, 0, 0, false, false)
