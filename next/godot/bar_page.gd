extends CanvasLayer
# The page "Control bar" of the main menu. The engine shows the real bar below it and follows every change; this only makes the
# text of the settings. What a setting may be stands in BarSettings.h alone: every text goes through bar_text() of the engine.
signal closed

const SIDES := {usa = "USA", air = "Air Force", laser = "Laser", swg = "Superweapon", china = "China", nuke = "Nuke", tank = "Tank", inf = "Infantry", gla = "GLA", toxin = "Toxin", demo = "Demolition", stealth = "Stealth"}
const COLORS := ["4aa3ff", "78d7ff", "42d6ba", "7cfa54", "c4f03c", "ffd650", "ffa032", "ff8024", "ff5c3c", "ff5660", "ff6ec7", "b88eff", "a8bace", "f0f0f0"]
const BUTTONS := {menu = "Menu", worker = "Worker", beacon = "Beacon", chat = "Chat"}

var app: Object # ZeroHourApp
var file := ""  # bar.cfg of the player
var side := 0
var settings := {}
var everybody := true
var saved := ""
var unit := 1.0
var rows := VBoxContainer.new()
var refresh: Array[Callable] = [] # each brings one control to the settings
var busy := false
var note := Label.new()

func _ready() -> void:
	layer = 50
	unit = minf(get_viewport().get_visible_rect().size.y / 1080.0, get_viewport().get_visible_rect().size.x / 1600.0)
	get_viewport().gui_embed_subwindows = true # lists open inside the game's window
	saved = app.bar_text(FileAccess.get_file_as_string(file) if FileAccess.file_exists(file) else "")
	build()
	take(saved)

func take(text: String) -> void:
	settings.clear()
	for part in app.bar_text(text).split(";", false):
		settings[part.get_slice("=", 0)] = part.get_slice("=", 1)
	everybody = not settings.keys().any(func(k: String) -> bool: return k.begins_with("color."))
	show_all()

func text() -> String:
	var parts := PackedStringArray()
	for key: String in settings:
		parts.append("%s=%s" % [key, settings[key]])
	return ";".join(parts)

func change(key: String, value: String) -> void:
	if busy:
		return
	settings[key] = value
	show_all()

func show_all() -> void:
	busy = true
	for r in refresh:
		r.call()
	busy = false
	app.set_bar(text(), side)

func close(keep: bool) -> void:
	if keep:
		var f := FileAccess.open(file, FileAccess.WRITE)
		if f == null:
			note.text = "The settings could not be saved in %s" % file
			return
		f.store_string(app.bar_text(text()).replace(";", "\n"))
		f.close()
	app.set_bar(text() if keep else saved, -1)
	closed.emit()
	queue_free()

func _unhandled_key_input(event: InputEvent) -> void:
	if event.is_pressed() and event.keycode == KEY_ESCAPE:
		get_viewport().set_input_as_handled()
		close(false)

func color_key() -> String:
	return "color" if everybody else "color." + SIDES.keys()[side]

func set_color(value: String) -> void: # "" is the general's own
	if everybody:
		for key: String in settings.keys():
			if key.begins_with("color"):
				settings.erase(key)
	if value.is_empty():
		settings.erase(color_key())
	else:
		settings[color_key()] = value
	show_all()

# The controls

func build() -> void:
	var theme := Theme.new()
	theme.default_font_size = roundi(20 * unit)
	for kind in ["Button", "OptionButton"]:
		theme.set_stylebox("normal", kind, box(Color("1b2631"), Color("3f5a70")))
		theme.set_stylebox("hover", kind, box(Color("26394a"), Color("78b4e0")))
		theme.set_stylebox("pressed", kind, box(Color("2f5472"), Color("9fd2f7")))
	theme.set_stylebox("normal", "LineEdit", box(Color("0a1016"), Color("3f5a70")))
	var panel := PanelContainer.new()
	panel.theme = theme
	var back := box(Color(0.04, 0.065, 0.09, 0.94), Color("3f5a70"))
	back.set_content_margin_all(22 * unit)
	panel.add_theme_stylebox_override("panel", back)
	panel.set_anchors_preset(Control.PRESET_CENTER_TOP)
	panel.grow_horizontal = Control.GROW_DIRECTION_BOTH
	panel.offset_top = 24 * unit
	add_child(panel)
	rows.add_theme_constant_override("separation", roundi(9 * unit))
	panel.add_child(rows)

	var title := Label.new()
	title.text = "Control bar"
	title.add_theme_font_size_override("font_size", roundi(30 * unit))
	rows.add_child(title)
	choice(row("Shown as"), SIDES.values(), func() -> int: return side, func(i: int) -> void:
		side = i
		show_all())
	palette()
	slider("Strength of the frames", "opacity", 40, 100)
	slider("Size of the bar", "bar", 80, 120)
	slider("Size of the radar", "radar", 80, 130)
	words("Radar", "side", {left = "Left", right = "Right"})
	words("Beside the stars", "name", {general = "General", player = "Your name", nothing = "Nothing"})
	words("Key letters", "letters", {off = "Off", on = "On"})
	order()
	share()
	var end := HBoxContainer.new()
	end.add_theme_constant_override("separation", roundi(10 * unit))
	rows.add_child(end)
	button(end, "Reset", func() -> void: take(""))
	note.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	note.clip_text = true
	end.add_child(note)
	button(end, "Cancel", func() -> void: close(false))
	button(end, "Save", func() -> void: close(true))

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

func row(label: String) -> HBoxContainer:
	var r := HBoxContainer.new()
	r.add_theme_constant_override("separation", roundi(8 * unit))
	var l := Label.new()
	l.text = label
	l.custom_minimum_size.x = 260 * unit
	r.add_child(l)
	rows.add_child(r)
	return r

func button(parent: Control, label: String, pressed: Callable) -> Button:
	var b := Button.new()
	b.text = label
	b.focus_mode = Control.FOCUS_NONE
	b.pressed.connect(pressed)
	parent.add_child(b)
	return b

func choice(r: Control, names: Array, now: Callable, chosen: Callable) -> void:
	var o := OptionButton.new()
	o.focus_mode = Control.FOCUS_NONE
	o.custom_minimum_size.x = 260 * unit
	for n: String in names:
		o.add_item(n)
	o.item_selected.connect(chosen)
	r.add_child(o)
	refresh.append(func() -> void: o.select(now.call()))

func words(label: String, key: String, all: Dictionary) -> void:
	var r := row(label)
	for word: String in all:
		var b := button(r, all[word], func() -> void: change(key, word))
		b.toggle_mode = true
		refresh.append(func() -> void: b.set_pressed_no_signal(settings[key] == word))

func slider(label: String, key: String, least: int, most: int) -> void:
	var r := row(label)
	var s := HSlider.new()
	s.min_value = least
	s.max_value = most
	s.step = 5
	s.focus_mode = Control.FOCUS_NONE
	s.scrollable = false
	s.custom_minimum_size = Vector2(420, 28) * unit
	s.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	s.value_changed.connect(func(v: float) -> void: change(key, str(int(v))))
	r.add_child(s)
	var l := Label.new()
	r.add_child(l)
	refresh.append(func() -> void:
		s.set_value_no_signal(int(settings[key]))
		l.text = settings[key] + " %")

func palette() -> void:
	var r := row("Colour")
	r.add_theme_constant_override("separation", roundi(5 * unit))
	for c: String in COLORS:
		var b := button(r, "", func() -> void: set_color(c))
		b.custom_minimum_size = Vector2(30, 30) * unit
		b.tooltip_text = "#" + c
		for state in ["normal", "hover", "pressed"]:
			var s := box(Color(c), Color.WHITE if state != "normal" else Color(c).darkened(0.4))
			s.set_content_margin_all(0)
			b.add_theme_stylebox_override(state, s)
	var hex := LineEdit.new()
	hex.placeholder_text = "4aa3ff"
	hex.max_length = 7
	hex.custom_minimum_size.x = 120 * unit
	hex.text_submitted.connect(func(t: String) -> void:
		if t.trim_prefix("#").length() == 6 and t.trim_prefix("#").is_valid_hex_number():
			set_color(t.trim_prefix("#").to_lower()))
	r.add_child(hex)
	refresh.append(func() -> void: hex.text = settings.get(color_key(), ""))
	var for_whom := row("")
	button(for_whom, "Each general's own", func() -> void: set_color(""))
	var all := button(for_whom, "Same for all generals", func() -> void:
		var now: String = settings.get(color_key(), "")
		everybody = not everybody
		if everybody: # the colour in sight for all
			set_color(now)
			return
		if not now.is_empty(): # from now on each has its own entry
			settings.erase("color")
			for who: String in SIDES:
				settings["color." + who] = now
		show_all())
	all.toggle_mode = true
	refresh.append(func() -> void: all.set_pressed_no_signal(everybody))

func order() -> void:
	var r := row("Side buttons from the top")
	for i in 4:
		var b := button(r, "", func() -> void: # goes one place up, the first one to the end
			var all: PackedStringArray = settings.buttons.split(",")
			var word := all[i]
			all.remove_at(i)
			all.insert(i - 1 if i > 0 else 3, word)
			change("buttons", ",".join(all)))
		b.tooltip_text = "Moves it one place up"
		refresh.append(func() -> void: b.text = BUTTONS[settings.buttons.split(",")[i]])

func share() -> void:
	var r := row("To share")
	var line := LineEdit.new()
	line.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	line.max_length = 600
	line.text_submitted.connect(func(t: String) -> void: take(t))
	r.add_child(line)
	button(r, "Copy", func() -> void:
		DisplayServer.clipboard_set(text())
		note.text = "Copied")
	button(r, "Paste", func() -> void:
		take(DisplayServer.clipboard_get().left(2000))
		note.text = "Taken from the clipboard")
	refresh.append(func() -> void: line.text = text())
