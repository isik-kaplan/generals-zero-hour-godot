extends CanvasLayer
# The page "Control bar" of the main menu. The engine shows the real bar below it and follows every change; this only makes the
# text of the settings. What a setting may be stands in BarSettings.h alone: every text goes through bar_text() of the engine.
signal closed

const SIDES := {usa = "USA", air = "Air Force", laser = "Laser", swg = "Superweapon", china = "China", nuke = "Nuke", tank = "Tank", inf = "Infantry", gla = "GLA", toxin = "Toxin", demo = "Demolition", stealth = "Stealth"}
const OWN := {usa = "4aa3ff", air = "78d7ff", laser = "ff5660", swg = "b88eff", china = "ff5c3c", nuke = "c4f03c", tank = "ffa032", inf = "ffd650", gla = "42d6ba", toxin = "7cfa54", demo = "ff8024", stealth = "a8bace"} # shown while nothing is chosen
const COLORS := ["4aa3ff", "78d7ff", "42d6ba", "7cfa54", "c4f03c", "ffd650", "ffa032", "ff8024", "ff5c3c", "ff5660", "ff6ec7", "b88eff", "a8bace", "808080", "ffffff", "000000"]
const BUTTONS := {menu = "Menu", worker = "Worker", beacon = "Beacon", chat = "Chat"}

var app: Object # ZeroHourApp
var file := ""  # bar.cfg of the player
var side := 0
var settings := {}
var everybody := true
var saved := ""
var unit := 1.0
var rows: VBoxContainer # the column that is being filled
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
			note.text = "Not saved"
			note.tooltip_text = "The settings could not be saved in %s" % file
			return
		f.store_string(app.bar_text(text()).replace(";", "\n"))
		f.close()
	app.set_bar(text() if keep else saved, -1)
	closed.emit()
	queue_free()

func _unhandled_key_input(event: InputEvent) -> void:
	if event.is_pressed() and event.keycode == KEY_ESCAPE and not get_parent().get("keys_page"):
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
	panel.offset_top = 16 * unit
	add_child(panel)
	var all := column(panel)
	var top := HBoxContainer.new()
	top.add_theme_constant_override("separation", roundi(20 * unit))
	all.add_child(top)
	var title := Label.new()
	title.text = "Control bar"
	title.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	title.add_theme_font_size_override("font_size", roundi(30 * unit))
	top.add_child(title)
	var shown := Label.new()
	shown.text = "Shown as"
	top.add_child(shown)
	choice(top, SIDES.values(), func() -> int: return side, func(i: int) -> void:
		side = i
		show_all())
	var two := HBoxContainer.new()
	two.add_theme_constant_override("separation", roundi(44 * unit))
	all.add_child(two)

	rows = column(two)
	head("Colour")
	palette()
	head("Size and strength")
	slider("Size of the bar", "bar", 80, 120)
	slider("Size of the radar", "radar", 80, 130)
	slider("Strength of the frames", "opacity", 40, 100)
	slider("Dark behind the buttons", "background", 0, 90)

	rows = column(two)
	head("What is shown")
	radar()
	switch("Selected unit", "selected")
	var both := switch("Stars", "stars")
	both.tooltip_text = "Without the stars F10 opens the generals' powers"
	var rank := Label.new()
	rank.text = "   Rank"
	both.add_child(rank)
	switches(both, "level")
	words("Beside the stars", "name", {general = "General", player = "Your name", nothing = "Nothing"})
	words("Match clock", "clock", {on = "On", off = "Off"})
	head("Buttons")
	corners()
	order()

	rows = all
	share()

func column(parent: Control) -> VBoxContainer:
	var c := VBoxContainer.new()
	c.add_theme_constant_override("separation", roundi(8 * unit))
	parent.add_child(c)
	return c

func head(label: String) -> void:
	var l := Label.new()
	l.text = label
	l.add_theme_color_override("font_color", Color("78b4e0"))
	rows.add_child(l)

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
	l.custom_minimum_size.x = 235 * unit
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
	o.custom_minimum_size.x = 220 * unit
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

func hidden(part: String) -> bool:
	return part in settings.hide.split(",", false)

func hide_part(part: String, off: bool) -> void:
	var all: PackedStringArray = settings.hide.split(",", false)
	while part in all:
		all.remove_at(all.find(part))
	if off:
		all.append(part)
	change("hide", ",".join(all))

func pick(r: Control, label: String, now: Callable, chosen: Callable) -> Button:
	var b := button(r, label, chosen)
	b.toggle_mode = true
	refresh.append(func() -> void: b.set_pressed_no_signal(now.call()))
	return b

func switch(label: String, part: String) -> HBoxContainer:
	var r := row(label)
	r.mouse_filter = Control.MOUSE_FILTER_STOP
	switches(r, part)
	return r

func switches(r: Control, part: String) -> void:
	pick(r, "On", func() -> bool: return not hidden(part), func() -> void: hide_part(part, false))
	pick(r, "Off", func() -> bool: return hidden(part), func() -> void: hide_part(part, true))

func radar() -> void:
	var r := row("Radar")
	for where: String in ["left", "right"]:
		pick(r, where.capitalize(), func() -> bool: return not hidden("radar") and settings.side == where, func() -> void:
			settings.side = where
			hide_part("radar", false))
	pick(r, "Off", func() -> bool: return hidden("radar"), func() -> void: hide_part("radar", true))

func corners() -> void:
	words("Show shortcut letters", "corner", {off = "Off", topleft = "Top left", topright = "Top right"})
	var r := row("")
	for word: String in ["bottomleft", "bottomright"]:
		pick(r, "Bottom left" if word == "bottomleft" else "Bottom right", func() -> bool: return settings.corner == word, func() -> void: change("corner", word))
	if ResourceLoader.exists("res://keys_page.gd") and get_parent().has_method("open_keys"):
		button(r, "Keys", func() -> void: get_parent().open_keys())

func slider(label: String, key: String, least: int, most: int) -> void:
	var r := row(label)
	var s := HSlider.new()
	s.min_value = least
	s.max_value = most
	s.step = 5
	s.focus_mode = Control.FOCUS_NONE
	s.scrollable = false
	s.custom_minimum_size = Vector2(330, 28) * unit
	s.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	s.value_changed.connect(func(v: float) -> void: change(key, str(int(v))))
	r.add_child(s)
	var l := Label.new()
	r.add_child(l)
	refresh.append(func() -> void:
		s.set_value_no_signal(int(settings[key]))
		l.text = settings[key] + " %")

func palette() -> void:
	var grid := GridContainer.new()
	grid.columns = 8
	grid.add_theme_constant_override("h_separation", roundi(8 * unit))
	grid.add_theme_constant_override("v_separation", roundi(8 * unit))
	rows.add_child(grid)
	for c: String in COLORS:
		var b := button(grid, "", func() -> void: set_color(c))
		b.custom_minimum_size = Vector2(66, 30) * unit
		b.tooltip_text = "#" + c
		for state in ["normal", "hover", "pressed"]:
			var s := box(Color(c), Color.WHITE if state != "normal" else Color(c).lerp(Color(0.5, 0.5, 0.5), 0.5))
			s.set_content_margin_all(0)
			b.add_theme_stylebox_override(state, s)
	var r := row("Your own colour")
	var picker := ColorPickerButton.new()
	picker.edit_alpha = false
	picker.focus_mode = Control.FOCUS_NONE
	picker.custom_minimum_size = Vector2(110, 36) * unit
	picker.tooltip_text = "Choose any colour"
	r.add_child(picker)
	var p := picker.get_picker()
	p.sampler_visible = false # it would look at the whole screen
	p.presets_visible = false
	p.color_modes_visible = false
	p.hex_visible = false # ours stands beside the button
	p.sliders_visible = false
	p.can_add_swatches = false
	p.add_theme_constant_override("sv_width", roundi(300 * unit))
	p.add_theme_constant_override("sv_height", roundi(300 * unit))
	picker.color_changed.connect(func(c: Color) -> void: set_color(c.to_html(false)))
	var hex := LineEdit.new()
	hex.placeholder_text = "#rrggbb"
	hex.max_length = 9
	hex.custom_minimum_size.x = 150 * unit
	hex.text_changed.connect(func(t: String) -> void:
		var c := t.strip_edges().trim_prefix("#").to_lower()
		var good := c.length() == 6 and c.is_valid_hex_number()
		hex.add_theme_color_override("font_color", Color("ffffff") if good or c.is_empty() else Color("ff9a8a"))
		if good:
			set_color(c))
	hex.text_submitted.connect(func(_t: String) -> void: hex.release_focus())
	r.add_child(hex)
	refresh.append(func() -> void:
		var now: String = settings.get(color_key(), "")
		picker.color = Color(now if not now.is_empty() else OWN.values()[side])
		if not hex.has_focus() or hex.text.strip_edges().trim_prefix("#").to_lower() != now: # not under the hands of who types
			hex.text = "" if now.is_empty() else "#" + now
			hex.remove_theme_color_override("font_color"))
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
	var r := row("Side buttons: drag to move,\nclick to switch off")
	r.tooltip_text = "Drag one to its place, click it to switch it off or on"
	r.mouse_filter = Control.MOUSE_FILTER_STOP
	for i in 4:
		var word := func() -> String: return settings.buttons.split(",")[i]
		var b := button(r, "", func() -> void: hide_part(word.call(), not hidden(word.call())))
		b.custom_minimum_size.x = 92 * unit
		b.tooltip_text = r.tooltip_text
		b.set_drag_forwarding(
			func(_at: Vector2) -> Variant:
				var held := Label.new()
				held.text = BUTTONS[word.call()]
				held.add_theme_font_size_override("font_size", roundi(20 * unit))
				b.set_drag_preview(held)
				return {side_button = word.call()},
			func(_at: Vector2, data: Variant) -> bool: return data is Dictionary and data.has("side_button"),
			func(_at: Vector2, data: Variant) -> void:
				var all: PackedStringArray = settings.buttons.split(",")
				all.remove_at(all.find(data.side_button))
				all.insert(i, data.side_button)
				change("buttons", ",".join(all)))
		refresh.append(func() -> void:
			b.text = BUTTONS[word.call()]
			b.modulate = Color(1, 1, 1, 0.35) if hidden(word.call()) else Color.WHITE)

func share() -> void:
	var r := row("To share")
	r.get_child(0).custom_minimum_size.x = 0
	var line := LineEdit.new()
	line.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	line.max_length = 2000
	line.text_submitted.connect(func(t: String) -> void: take(t))
	r.add_child(line)
	button(r, "Copy", func() -> void:
		DisplayServer.clipboard_set(text())
		note.text = "Copied")
	button(r, "Paste", func() -> void:
		take(DisplayServer.clipboard_get().left(2000))
		note.text = "Pasted")
	refresh.append(func() -> void: line.text = text())
	note.custom_minimum_size.x = 90 * unit
	note.clip_text = true
	r.add_child(note)
	button(r, "Reset", func() -> void: take(""))
	button(r, "Cancel", func() -> void: close(false))
	button(r, "Save", func() -> void: close(true))
