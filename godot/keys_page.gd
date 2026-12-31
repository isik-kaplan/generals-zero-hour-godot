extends CanvasLayer
# The page "Keys": every key of a match can be changed here, in the look of bar_page.gd. What a key may be stands in KeySettings.h
# alone. A key is a place on the keyboard ("ctrl+b" as on an American one); the page shows what is printed there on this keyboard.
signal closed

const KINDS := ["Orders", "Selection", "Teams", "View", "Game", "Watching", "Powers", "USA", "China", "GLA", "All armies"]
const NAMES := {
	stop = "Stop", scatter = "Scatter", create_formation = "Formation", all_cheer = "Cheer", forceattack = "Attack anything (hold)", waypoints = "Waypoints (hold)", prefer_selection = "Add to the selection (hold)",
	forcemove = "Move without attacking (hold)", select_matching_units = "Units of the same kind", select_next_unit = "Next unit", select_prev_unit = "Previous unit", select_next_worker = "Next worker", select_prev_worker = "Previous worker",
	select_next_idle_worker = "Next idle worker", select_hero = "Hero", select_all = "All units", select_all_aircraft = "All aircraft", view_command_center = "Go to the command center", view_last_radar_event = "Go to the last event",
	camera_rotate_left = "Turn left (hold)", camera_rotate_right = "Turn right (hold)", camera_zoom_in = "Closer (hold)", camera_zoom_out = "Farther (hold)", camera_reset = "Turn and height as at first",
	alt_camera_rotate_left = "Turn a step to the left", alt_camera_rotate_right = "Turn a step to the right", toggle_camera_tracking_drawable = "Follow the selected unit",
	scroll_up = "Move up (hold)", scroll_down = "Move down (hold)", scroll_left = "Move left (hold)", scroll_right = "Move right (hold)",
	chat_allies = "Chat with allies", chat_everyone = "Chat with everyone", chat_players = "Chat with players", diplomacy = "Players and messages", place_beacon = "Place a beacon", delete_beacon = "Remove the beacon", toggle_control_bar = "Hide the control bar",
	take_screenshot = "Picture of the screen", take_screenshot_png = "Picture of the screen, PNG", toggle_lower_details = "Fewer details", increase_max_render_fps = "More pictures a second", decrease_max_render_fps = "Fewer pictures a second",
	increase_logic_time_scale = "Faster, alone only", decrease_logic_time_scale = "Slower, alone only", toggle_pause_alt = "Pause, alone only", step_frame_alt = "One step while paused, alone only",
	toggle_fast_forward_replay = "Fast forward", toggle_pause = "Pause", step_frame = "One step while paused", toggle_player_observer = "Next player",
	options = "Menu", demo_instant_quit = "Quit at once"}

var app: Object   # ZeroHourApp
var codes := {}   # Godot's physical key: scan code
var labels := PackedStringArray() # what is printed on the keyboard, by scan code
var file := ""    # keys.cfg of the player
var all: Array[Dictionary] = []
var mine := {}    # name: key, only what differs. Names of a pack that is not loaded now stay.
var place := false
var kind := "Orders"
var search := ""
var taking := {}  # the entry whose new key is waited for
var wanted := ""  # its new key, while the page asks what to do about the others
var names := {}   # scan code: name in keys.cfg
var unit := 1.0
var list := VBoxContainer.new()
var kinds := {}
var grid := Button.new()
var note := Label.new()
var answers := HBoxContainer.new()
var row_box: StyleBox

func _ready() -> void:
	layer = 51 # over the page of the control bar
	var screen := get_viewport().get_visible_rect().size
	unit = minf(screen.y / 1080.0, screen.x / 1600.0)
	for c in 256:
		var n: String = app.key_name(c)
		if not n.is_empty():
			names[c] = n
	for e: Dictionary in app.key_list():
		describe(e)
		all.append(e)
	all.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a.title.naturalnocasecmp_to(b.title) < 0)
	build()
	var f := FileAccess.open(file, FileAccess.READ)
	take(f.get_buffer(100000).get_string_from_ascii() if f else "") # no more than the game reads

func describe(e: Dictionary) -> void:
	var n: String = e.name
	e.title = NAMES.get(n, "")
	if e.title.is_empty():
		var own: String = e.text.replace("\n", " ").strip_edges()
		e.title = own if not own.is_empty() and not own.begins_with("MISSING:") else n.get_slice(":", n.get_slice_count(":") - 1).replace("_", " ").capitalize()
	e.kind = "Orders"
	if not e.where:
		e.kind = "Powers" if e.power else {1: "USA", 2: "China", 4: "GLA"}.get(e.armies, "All armies")
	elif "_team" in n:
		e.kind = "Teams"
		e.title = {create = "Make team ", select = "Select team ", add = "Add team ", view = "Go to team "}.get(n.get_slice("_", 0), n) + n.right(1)
	elif e.where == 4:
		e.kind = "Watching"
	elif n.begins_with("select_"):
		e.kind = "Selection"
	elif n.begins_with("save_view") or n.begins_with("view_view"):
		e.kind = "View"
		e.title = ("Remember place " if n.begins_with("save") else "Go to place ") + n.right(1)
	elif "camera" in n or n.begins_with("scroll_") or n.begins_with("view_"):
		e.kind = "View"
	elif not n in ["stop", "scatter", "deploy", "follow", "create_formation", "all_cheer", "forceattack", "waypoints", "prefer_selection", "forcemove"]:
		e.kind = "Game"

func take(text: String) -> void:
	mine.clear()
	place = false
	for line: String in app.keys_text(text).split("\n", false):
		if line == "place=on":
			place = true
		else:
			mine[line.get_slice("=", 0)] = line.get_slice("=", 1)
	stop_taking()

func text() -> String:
	var t := "place=on\n" if place else ""
	for n: String in mine:
		t += "%s=%s\n" % [n, mine[n]]
	return t

func close(keep: bool) -> void:
	if keep:
		var f := FileAccess.open(file, FileAccess.WRITE)
		if f == null:
			say("The keys could not be saved in %s" % file)
			return
		f.store_string(app.keys_text(text()))
		f.close()
		app.set_keys(text())
	closed.emit()
	queue_free()

# Keys

func key_of(e: Dictionary) -> String:
	return mine.get(e.name, e.own)

func set_key(e: Dictionary, key: String) -> void:
	if key == e.own:
		mine.erase(e.name)
	else:
		mine[e.name] = key

func shown(key: String) -> String:
	if key == "none":
		return "No key"
	var out := PackedStringArray()
	for part in key.split("+"):
		var code: Variant = names.find_key(part)
		out.append(part.capitalize() if code == null else labels[code] if code < labels.size() and not labels[code].is_empty() else part.to_upper())
	return "+".join(out)

# Are these two ever there at the same time?
static func together(a: Dictionary, b: Dictionary) -> bool:
	if a.where and b.where:
		return (a.where & b.where) != 0
	if a.where or b.where:
		return ((a.where | b.where) & 2) != 0
	if a.power or b.power:
		return not a.armies or not b.armies or (a.armies & b.armies) != 0
	for s in a.sets:
		if b.sets.has(s):
			return true
	return false

func others(e: Dictionary, key: String) -> Array[Dictionary]:
	var found: Array[Dictionary] = []
	if key != "none":
		for o in all:
			if o.name != e.name and key_of(o) == key and together(e, o):
				found.append(o)
	return found

# Ctrl, Alt or Shift alone only for what is held, and such things take no second key.
func fits(e: Dictionary, key: String) -> bool:
	var alone: bool = key.get_slice("+", key.get_slice_count("+") - 1) in ["ctrl", "alt", "shift"]
	if key == "none":
		return true
	if e.name.begins_with("scroll_"):
		return not "+" in key and not alone
	return not "+" in key if e.held else not alone

func of_place(e: Dictionary) -> bool: # the switch gives this button its key
	return place and not e.where and not e.power and not e.sets.is_empty() and e.name != "controlbar:sell"

func _input(event: InputEvent) -> void:
	if not event is InputEventKey or taking.is_empty():
		return
	get_viewport().set_input_as_handled()
	if event.echo:
		return
	if event.physical_keycode == KEY_ESCAPE:
		if event.pressed:
			stop_taking()
		return
	if not wanted.is_empty():
		return
	var mod: String = {KEY_CTRL: "ctrl", KEY_ALT: "alt", KEY_SHIFT: "shift"}.get(event.physical_keycode, "")
	var key := mod
	if mod.is_empty():
		if not event.pressed:
			return
		key = names.get(codes.get(event.physical_keycode, 0), "")
		if key.is_empty():
			say("This key cannot be used. " + question())
			return
		key = ("ctrl+" if event.ctrl_pressed else "") + ("alt+" if event.alt_pressed else "") + ("shift+" if event.shift_pressed else "") + key
	elif event.pressed or not taking.held:
		return # it may belong to the key that follows
	offer(key)

func _unhandled_key_input(event: InputEvent) -> void:
	if event.is_pressed() and event.physical_keycode == KEY_ESCAPE:
		get_viewport().set_input_as_handled()
		close(false)

func question() -> String:
	return "Press the new key for \"%s\"." % taking.title

func start_taking(e: Dictionary) -> void:
	taking = e
	wanted = ""
	answer([["No key", func() -> void: offer("none")], ["Cancel", stop_taking]])
	say(question())
	show_list()

func stop_taking(why := "") -> void:
	taking = {}
	wanted = ""
	answer([["Reset all", func() -> void: take("")], ["Cancel", func() -> void: close(false)], ["Save", func() -> void: close(true)]])
	say(why)
	show_list()

func titles(some: Array[Dictionary]) -> String:
	var t := PackedStringArray()
	for o in some.slice(0, 3):
		t.append("\"%s\"" % o.title + (" (%s)" % o.kind if o.kind in ["USA", "China", "GLA", "All armies"] else ""))
	return ", ".join(t) + (" and %d more" % (some.size() - 3) if some.size() > 3 else "")

func offer(key: String) -> void:
	if not fits(taking, key):
		say(("This is held, so it takes one key alone. " if taking.held else "This needs a key besides Ctrl, Alt and Shift. ") + question())
		return
	var used := others(taking, key)
	for o in used:
		if o.fixed:
			say("%s stays with \"%s\". %s" % [shown(key), o.title, question()])
			return
	if used.is_empty():
		var e := taking
		set_key(e, key)
		stop_taking(place_warning(e, key))
		return
	wanted = key
	say("%s is already used by %s." % [shown(key), titles(used)])
	answer([["Swap", swap], ["Use for both", func() -> void:
		set_key(taking, wanted)
		stop_taking()], ["Cancel", stop_taking]])

func swap() -> void:
	var before := key_of(taking)
	var used := others(taking, wanted)
	set_key(taking, wanted)
	var after: Array[Dictionary] = []
	for o in used:
		set_key(o, before if fits(o, before) else "none")
	for o in used:
		for p in others(o, key_of(o)):
			if not p in used and not p in after:
				after.append(p)
	stop_taking("" if after.is_empty() else "%s now has %s, like %s." % [titles(used), shown(before), titles(after)])

func place_warning(e: Dictionary, key: String) -> String:
	var letters := "qwertyuasdfghj"
	return "While a button of the commands has %s by its place, the button gets it." % shown(key) if place and e.where & 2 and key.length() == 1 and key in letters else ""

# The controls

func say(what: String) -> void:
	note.text = what

func answer(buttons: Array) -> void:
	for c in answers.get_children():
		answers.remove_child(c)
		c.queue_free()
	for b: Array in buttons:
		button(answers, b[0], b[1])

func show_list() -> void:
	for c in list.get_children():
		list.remove_child(c)
		c.queue_free()
	for k: String in kinds:
		kinds[k].set_pressed_no_signal(k == kind and search.is_empty())
	grid.set_pressed_no_signal(place)
	grid.text = "On" if place else "Off"
	for k: String in KINDS:
		if search.is_empty() and k != kind:
			continue
		var head: Label = null
		for e in all:
			if e.kind != k or e.fixed or not (search.is_empty() or search in e.title.to_lower() or search == shown(key_of(e)).to_lower()):
				continue
			if head == null:
				head = Label.new()
				head.text = k
				head.add_theme_color_override("font_color", Color("78b4e0"))
				list.add_child(head)
			list.add_child(entry(e))

func entry(e: Dictionary) -> Control:
	var p := PanelContainer.new()
	p.add_theme_stylebox_override("panel", row_box)
	var r := HBoxContainer.new()
	r.add_theme_constant_override("separation", roundi(8 * unit))
	p.add_child(r)
	var l := Label.new()
	l.text = e.title
	l.clip_text = true
	l.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	r.add_child(l)
	if mine.has(e.name) and not of_place(e):
		button(r, "Reset", func() -> void:
			set_key(e, e.own)
			var used := others(e, e.own)
			stop_taking("" if used.is_empty() else "%s is also used by %s." % [shown(e.own), titles(used)]))
	var b := button(r, "By its place" if of_place(e) else "Press a key" if taking == e else shown(key_of(e)), func() -> void: start_taking(e))
	b.custom_minimum_size.x = 210 * unit
	b.disabled = of_place(e)
	b.toggle_mode = true
	b.set_pressed_no_signal(taking == e)
	if mine.has(e.name) and not b.disabled:
		b.add_theme_color_override("font_color", Color("ffd650"))
	return p

func build() -> void:
	var theme := Theme.new()
	theme.default_font_size = roundi(20 * unit)
	theme.set_stylebox("normal", "Button", box(Color("1b2631"), Color("3f5a70")))
	theme.set_stylebox("hover", "Button", box(Color("26394a"), Color("78b4e0")))
	theme.set_stylebox("pressed", "Button", box(Color("2f5472"), Color("9fd2f7")))
	theme.set_stylebox("disabled", "Button", box(Color("121a22"), Color("26333f")))
	theme.set_stylebox("normal", "LineEdit", box(Color("0a1016"), Color("3f5a70")))
	row_box = StyleBoxFlat.new()
	row_box.bg_color = Color(1, 1, 1, 0.03)
	row_box.content_margin_left = 12 * unit
	var shade := ColorRect.new() # nothing below this page gets the mouse
	shade.color = Color(0, 0, 0, 0.45)
	shade.set_anchors_preset(Control.PRESET_FULL_RECT)
	add_child(shade)
	var panel := PanelContainer.new()
	panel.theme = theme
	var back := box(Color(0.04, 0.065, 0.09, 0.97), Color("3f5a70"))
	back.set_content_margin_all(22 * unit)
	panel.add_theme_stylebox_override("panel", back)
	panel.set_anchors_preset(Control.PRESET_CENTER)
	panel.grow_horizontal = Control.GROW_DIRECTION_BOTH
	panel.grow_vertical = Control.GROW_DIRECTION_BOTH
	add_child(panel)
	var rows := VBoxContainer.new()
	rows.add_theme_constant_override("separation", roundi(12 * unit))
	panel.add_child(rows)

	var top := HBoxContainer.new()
	top.add_theme_constant_override("separation", roundi(12 * unit))
	rows.add_child(top)
	var title := Label.new()
	title.text = "Keys"
	title.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	title.add_theme_font_size_override("font_size", roundi(30 * unit))
	top.add_child(title)
	var find := LineEdit.new()
	find.placeholder_text = "Search a name or a key"
	find.clear_button_enabled = true
	find.max_length = 40
	find.custom_minimum_size.x = 360 * unit
	find.text_changed.connect(func(t: String) -> void:
		search = t.strip_edges().to_lower()
		show_list())
	top.add_child(find)

	var by := HBoxContainer.new()
	by.add_theme_constant_override("separation", roundi(12 * unit))
	rows.add_child(by)
	var what := Label.new()
	var keys := PackedStringArray()
	for n in "qwertyuasdfghj":
		keys.append(shown(n))
	what.text = "Keys by place: the buttons of the commands have %s / %s as they stand in the bar" % [" ".join(keys.slice(0, 7)), " ".join(keys.slice(7))]
	what.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	by.add_child(what)
	by.add_child(grid)
	grid.toggle_mode = true
	grid.focus_mode = Control.FOCUS_NONE
	grid.custom_minimum_size.x = 90 * unit
	grid.pressed.connect(func() -> void:
		place = not place
		stop_taking("While a button is there, its key does nothing else." if place else ""))

	var middle := HBoxContainer.new()
	middle.add_theme_constant_override("separation", roundi(18 * unit))
	rows.add_child(middle)
	var left := VBoxContainer.new()
	left.add_theme_constant_override("separation", roundi(6 * unit))
	left.custom_minimum_size.x = 190 * unit
	middle.add_child(left)
	for k: String in KINDS:
		var b := button(left, k, func() -> void:
			kind = k
			search = ""
			find.text = ""
			show_list())
		b.toggle_mode = true
		kinds[k] = b
	var scroll := ScrollContainer.new()
	scroll.custom_minimum_size = Vector2(960, 640) * unit
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	middle.add_child(scroll)
	list.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	list.add_theme_constant_override("separation", roundi(4 * unit))
	scroll.add_child(list)

	var end := HBoxContainer.new()
	end.add_theme_constant_override("separation", roundi(10 * unit))
	rows.add_child(end)
	note.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	note.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	note.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	note.custom_minimum_size.y = 56 * unit # two lines, so that nothing jumps
	note.add_theme_color_override("font_color", Color("ffd650"))
	end.add_child(note)
	answers.add_theme_constant_override("separation", roundi(10 * unit))
	answers.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	end.add_child(answers)

func box(color: Color, edge: Color) -> StyleBoxFlat:
	var b := StyleBoxFlat.new()
	b.bg_color = color
	b.border_color = edge
	b.set_border_width_all(maxi(1, roundi(1.5 * unit)))
	b.set_corner_radius_all(roundi(3 * unit))
	b.set_content_margin_all(7 * unit)
	b.content_margin_left = 14 * unit
	b.content_margin_right = 14 * unit
	return b

func button(parent: Control, label: String, pressed: Callable) -> Button:
	var b := Button.new()
	b.text = label
	b.focus_mode = Control.FOCUS_NONE
	b.pressed.connect(pressed)
	parent.add_child(b)
	return b
