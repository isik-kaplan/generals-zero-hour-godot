extends CanvasLayer
# Selecting units and giving orders. Left click or drag selects, right click moves or attacks, A then left click attack-moves,
# S stops, Escape cancels. Buttons at the bottom build things.
var main: Node
var game: ZeroHour
var objects: Array = []
var selected: Array[int] = []
var overlay := Control.new()
var panel := HFlowContainer.new()
var status := Label.new()
var drag_from := Vector2.ZERO
var dragging := false
var mouse := Vector2.ZERO
var attack_move := false
var placing := -1        # template of the building being placed
var placing_builder := 0
var panel_for := 0

func _ready() -> void:
	game = main.game
	overlay.set_anchors_preset(Control.PRESET_FULL_RECT)
	overlay.mouse_filter = Control.MOUSE_FILTER_IGNORE
	overlay.draw.connect(draw_overlay)
	add_child(overlay)
	status.position = Vector2(12, 34)
	add_child(status)
	panel.set_anchors_and_offsets_preset(Control.PRESET_BOTTOM_WIDE, Control.PRESET_MODE_MINSIZE, 8)
	panel.grow_vertical = Control.GROW_DIRECTION_BEGIN
	add_child(panel)
	var timer := Timer.new()
	timer.wait_time = 0.1
	timer.timeout.connect(refresh)
	add_child(timer)
	timer.start()
	refresh()

func look_home() -> void:
	var sum := Vector3.ZERO
	var n := 0
	for o in objects:
		if o.own:
			sum += o.position
			n += 1
	if n:
		main.focus = sum / n
		main.place_camera()

func refresh() -> void:
	objects = game.objects()
	var alive := {}
	for o in objects:
		if o.own:
			alive[o.id] = true
	selected = selected.filter(func(id): return alive.has(id))
	var p: Dictionary = game.player()
	if p:
		status.text = "%s   $%d   power %d / %d" % [p.side, p.money, p.power_used, p.power_made]
	show_buttons()

func find(id: int) -> Dictionary:
	for o in objects:
		if o.id == id:
			return o
	return {}

func show_buttons() -> void:
	var id := selected[0] if selected.size() == 1 else 0
	var list: Array = game.buttons(id) if id else []
	list = list.filter(func(b): return b.kind != 0)
	if id != panel_for or panel.get_child_count() != list.size():
		panel_for = id
		for c in panel.get_children():
			panel.remove_child(c)
			c.queue_free()
		for b in list:
			var button := Button.new()
			button.focus_mode = Control.FOCUS_NONE
			button.pressed.connect(press.bind(id, b.kind, b.thing))
			panel.add_child(button)
	for i in list.size():
		var button: Button = panel.get_child(i)
		button.text = "%s\n$%d" % [String(list[i].label).replace("&", ""), list[i].cost]
		button.disabled = not list[i].available

func press(id: int, kind: int, thing: int) -> void:
	if kind == 1:
		game.produce(thing)
	elif kind == 2:
		placing = thing
		placing_builder = id
	elif kind == 3:
		game.upgrade(id, thing)

func object_at(screen: Vector2) -> Dictionary:
	var best := {}
	var best_distance := INF
	for o in objects:
		if main.camera.is_position_behind(o.position):
			continue
		var at: Vector2 = main.camera.unproject_position(o.position)
		var edge: Vector2 = main.camera.unproject_position(o.position + main.camera.global_basis.x * o.radius)
		var d := at.distance_to(screen)
		if d < maxf(at.distance_to(edge), 14.0) and d < best_distance:
			best = o
			best_distance = d
	return best

func choose(ids: Array[int], add: bool) -> void:
	if add:
		for id in selected:
			if not ids.has(id):
				ids.append(id)
	selected = ids
	game.select(PackedInt64Array(selected))
	show_buttons()

func cancel() -> void:
	placing = -1
	attack_move = false

func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseMotion:
		mouse = event.position
	elif event is InputEventKey and event.pressed and not event.echo:
		match event.keycode:
			KEY_A: attack_move = not selected.is_empty()
			KEY_S: game.stop()
			KEY_ESCAPE:
				if placing >= 0 or attack_move:
					cancel()
				else:
					choose([], false)
	elif event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT:
		mouse = event.position
		if event.pressed:
			left_down(event)
		elif dragging:
			dragging = false
			finish_selection(event)
	elif event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_RIGHT and event.pressed:
		right_click(event.position)

func left_down(event: InputEventMouseButton) -> void:
	var at: Vector3 = main.ground_at(event.position)
	if placing >= 0:
		if game.can_place(placing_builder, placing, at.x, at.z, 0.0):
			game.construct(placing, at.x, at.z, 0.0)
			cancel()
	elif attack_move:
		game.attack_move(at.x, at.z)
		cancel()
	else:
		dragging = true
		drag_from = event.position

func finish_selection(event: InputEventMouseButton) -> void:
	var ids: Array[int] = []
	if drag_from.distance_to(event.position) < 6:
		var o := object_at(event.position)
		if o and o.own:
			ids.append(o.id)
	else:
		var box := Rect2(drag_from, event.position - drag_from).abs()
		for o in objects:
			if o.own and o.can_move and not main.camera.is_position_behind(o.position) and box.has_point(main.camera.unproject_position(o.position)):
				ids.append(o.id)
	choose(ids, event.shift_pressed)

func right_click(screen: Vector2) -> void:
	if placing >= 0 or attack_move:
		cancel()
		return
	if selected.is_empty():
		return
	var target := object_at(screen)
	var at: Vector3 = main.ground_at(screen)
	var first := find(selected[0])
	if target and not target.own and target.slot >= 0:
		game.attack(target.id)
	elif first and first.building:
		game.rally(first.id, at.x, at.z)
	else:
		game.move(at.x, at.z)

func _process(_delta: float) -> void:
	overlay.queue_redraw()

func draw_overlay() -> void:
	if dragging:
		overlay.draw_rect(Rect2(drag_from, mouse - drag_from).abs(), Color(0.6, 1, 0.6), false, 1.5)
	for o in objects:
		if not selected.has(o.id) or main.camera.is_position_behind(o.position):
			continue
		var at: Vector2 = main.camera.unproject_position(o.position)
		var wide: float = maxf(at.distance_to(main.camera.unproject_position(o.position + main.camera.global_basis.x * o.radius)), 10.0)
		overlay.draw_arc(at, wide, 0, TAU, 32, Color(0.5, 1, 0.5), 1.5, true)
		var part: float = o.health / maxf(o.max_health, 1.0)
		overlay.draw_rect(Rect2(at + Vector2(-wide, -wide - 8), Vector2(wide * 2, 4)), Color(0, 0, 0, 0.6))
		overlay.draw_rect(Rect2(at + Vector2(-wide, -wide - 8), Vector2(wide * 2 * part, 4)), Color(1 - part, part, 0.1))
	if placing >= 0:
		var spot: Vector3 = main.ground_at(mouse)
		var fine: bool = game.can_place(placing_builder, placing, spot.x, spot.z, 0.0)
		overlay.draw_circle(mouse, 26, Color(0.3, 1, 0.3, 0.4) if fine else Color(1, 0.2, 0.2, 0.4))
	if attack_move:
		overlay.draw_arc(mouse, 14, 0, TAU, 24, Color.RED, 2)
