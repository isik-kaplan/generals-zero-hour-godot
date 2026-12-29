extends Node
# Plays the first minutes with simulated mouse clicks: godot --headless --path godot -- uitest
var main: Node
var c: Node
var failed := false

func check(ok: bool, what: String) -> void:
	print(("UI ok   " if ok else "UI FAIL ") + what)
	failed = failed or not ok

func click(at: Vector2, button := MOUSE_BUTTON_LEFT, to := Vector2.INF) -> void:
	for down in [true, false]:
		var e := InputEventMouseButton.new()
		e.button_index = button
		e.pressed = down
		e.position = at if down or to == Vector2.INF else to
		e.global_position = e.position
		get_viewport().push_input(e)

func turns(n: int) -> void:
	for i in n:
		main.game.tick()
	main.show_scene()
	c.refresh()

func screen(p: Vector3) -> Vector2:
	return main.camera.unproject_position(p)

func own(filter: Callable) -> Array:
	return c.objects.filter(func(o): return o.own and filter.call(o))

func _ready() -> void:
	main = get_parent()
	c = main.commands
	main.running = false # turns are run here, as fast as possible
	run.call_deferred()

func run() -> void:
	await get_tree().process_frame
	turns(60)
	c.look_home()
	var money: int = main.game.player().money
	check(money > 0, "player has money: %s" % main.game.player())
	var dozers := own(func(o): return o.can_build)
	check(dozers.size() == 1, "one builder at the start")
	var dozer: Dictionary = dozers[0]
	main.focus = dozer.position
	main.zoom = 300
	main.place_camera()
	click(screen(dozer.position))
	check(c.selected == [int(dozer.id)], "a click selects the builder")
	var target: Vector3 = dozer.position + Vector3(60, 0, 50)
	click(screen(Vector3(target.x, main.ground_height(target.x, target.z), target.z)), MOUSE_BUTTON_RIGHT)
	turns(150)
	var moved: Vector3 = c.find(dozer.id).position
	check(moved.distance_to(dozer.position) > 30, "right click moves it: %.0f units" % moved.distance_to(dozer.position))
	var names := []
	for b in c.panel.get_children():
		names.append(b.text.replace("\n", " "))
	print("UI      build buttons: ", names)
	var button: Button = null
	for b in c.panel.get_children():
		if not b.disabled and button == null:
			button = b
	check(button != null, "a building can be chosen")
	var before := own(func(o): return o.building).size()
	button.pressed.emit()
	var placed := false
	for r in range(80, 400, 40):
		for a in 12:
			var p: Vector3 = moved + Vector3(cos(a * TAU / 12), 0, sin(a * TAU / 12)) * r
			p.y = main.ground_height(p.x, p.z)
			var s := screen(p)
			if not placed and get_viewport().get_visible_rect().has_point(s) and main.game.can_place(c.placing_builder, c.placing, main.ground_at(s).x, main.ground_at(s).z, 0.0):
				click(s)
				placed = true
	check(placed and c.placing == -1, "a click places the building")
	turns(300)
	check(own(func(o): return o.building).size() == before + 1, "construction started")
	check(main.game.player().money < money, "it cost money: %d left" % main.game.player().money)
	turns(1800)
	var made := false
	for f in own(func(o): return o.can_produce):
		c.choose([int(f.id)] as Array[int], false)
		turns(2)
		for b in main.game.buttons(f.id):
			if b.kind == 1 and b.available and not made:
				var count := own(func(o): return o.can_move).size()
				main.game.produce(b.thing)
				turns(900)
				made = own(func(o): return o.can_move).size() > count
				print("UI      trained: ", b.label)
	check(made, "a building trains a unit")
	click(Vector2(5, 5), MOUSE_BUTTON_LEFT, get_viewport().get_visible_rect().size - Vector2(5, 5))
	print("UI      box selection: ", c.selected.size(), " units")
	check(c.selected.size() >= 1 and c.selected.all(func(id): return c.find(id).can_move), "dragging a box selects units")
	print("UI RESULT ", "FAILED" if failed else "PASSED")
	get_tree().quit(1 if failed else 0)
