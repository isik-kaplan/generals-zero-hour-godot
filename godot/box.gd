extends CanvasLayer
# What Godot itself shows over the main menu: one button at the bottom left, and a box with a question, in the look of bar_page.gd. Used by updater.gd and link.gd.
signal chosen(number: int)
var in_menu := false # the main menu is open and no match runs, from the engine
var button := Button.new()
var keys := Button.new() # opens the page for the keys
var web := Button.new() # opens the website
var address := "" # of the website; without one its button does not show
var panel := PanelContainer.new()
var title := Label.new()
var text := Label.new()
var bar := ProgressBar.new()
var check := CheckBox.new()
var row := HBoxContainer.new()

func _ready() -> void:
	layer = 50
	button.position = Vector2(98, 786)
	button.visible = false
	add_child(button)
	keys.position = Vector2(98, 738)
	keys.text = "Keys"
	keys.visible = false
	add_child(keys)
	web.position = Vector2(98, 690)
	web.text = "Website"
	web.visible = false
	web.pressed.connect(func() -> void: OS.shell_open(address))
	add_child(web)
	panel.visible = false
	panel.add_theme_stylebox_override("panel", frame(Color(0.04, 0.065, 0.09, 0.94), Color("3f5a70"), 22))
	add_child(panel)
	var all := VBoxContainer.new()
	all.add_theme_constant_override("separation", 16)
	panel.add_child(all)
	title.add_theme_font_size_override("font_size", 28)
	text.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	text.custom_minimum_size.x = 640
	text.max_lines_visible = 18
	row.add_theme_constant_override("separation", 16)
	for c: Control in [title, text, bar, check, row]:
		all.add_child(c)
	for c: Control in [button, keys, web, text, bar, check]:
		c.add_theme_font_size_override("font_size", 19)
	look(button)
	look(keys)
	look(web)
	check.focus_mode = Control.FOCUS_NONE

func frame(fill: Color, line: Color, margin: int) -> StyleBoxFlat:
	var s := StyleBoxFlat.new()
	s.bg_color = fill
	s.border_color = line
	s.set_border_width_all(2)
	s.set_corner_radius_all(3)
	s.set_content_margin_all(margin)
	return s

func look(b: Button) -> void:
	b.focus_mode = Control.FOCUS_NONE # the keys belong to the game
	b.add_theme_font_size_override("font_size", 19)
	b.add_theme_stylebox_override("normal", frame(Color("1b2631"), Color("3f5a70"), 7))
	b.add_theme_stylebox_override("hover", frame(Color("26394a"), Color("78b4e0"), 7))
	b.add_theme_stylebox_override("pressed", frame(Color("2f5472"), Color("9fd2f7"), 7))

func _process(_delta: float) -> void:
	var screen := get_viewport().get_visible_rect().size
	scale = Vector2.ONE * screen.y / 900.0
	button.visible = in_menu and not panel.visible and not button.text.is_empty()
	keys.visible = in_menu and not panel.visible
	web.visible = keys.visible and not address.is_empty()
	panel.reset_size()
	panel.position = ((screen / scale - panel.size) / 2).round()

# Shows the box and goes on; chosen tells the number of the button. part: 0 to 1 for a progress bar.
func tell(head: String, body: String, buttons: Array, with_check := false, part := -1.0) -> void:
	title.text = head
	text.text = body
	check.visible = with_check
	bar.visible = part >= 0
	bar.value = part * 100
	for c in row.get_children():
		row.remove_child(c)
		c.queue_free()
	for i in buttons.size():
		var b := Button.new()
		b.text = buttons[i]
		look(b)
		b.pressed.connect(func() -> void: chosen.emit(i))
		row.add_child(b)
	panel.visible = true

func ask(head: String, body: String, buttons: Array, with_check := false) -> int:
	tell(head, body, buttons, with_check)
	var number: int = await chosen
	panel.visible = false
	return number

# True: this input is for the box, and the game must not see it.
func takes(event: InputEvent) -> bool:
	if panel.visible:
		if event is InputEventKey and event.pressed and event.physical_keycode == KEY_ESCAPE and row.get_child_count():
			chosen.emit(row.get_child_count() - 1) # the last button always means no
		return true
	return event is InputEventMouseButton and over(event.position)

func over(at: Vector2) -> bool:
	return panel.visible or [button, keys, web].any(func(b: Button) -> bool: return b.visible and b.get_global_rect().has_point(at / scale))
