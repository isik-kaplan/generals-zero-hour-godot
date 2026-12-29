extends SceneTree
# The ground by calculation, without a picture. For one map (map=...): the layers and points of ground_piece against the engine's
# own pixels of each cell, and what the light makes of them. Run with godot --headless --path godot --script res://groundcheck.gd -- map=...
func _init() -> void:
	var options := {}
	for a: String in OS.get_cmdline_user_args():
		options[a.get_slice("=", 0)] = a.trim_prefix(a.get_slice("=", 0) + "=")
	var g := ZeroHour.new()
	var root: String = options.get("root", ProjectSettings.globalize_path("res://").path_join("..").simplify_path())
	var user: String = root + "/out/" + options.get("user", "look-ground")
	DirAccess.make_dir_recursive_absolute(user)
	var problem := g.start({game_dir = root + "/run-full/", base_dir = root + "/run-full/ZH_Generals/", user_dir = user + "/", map = options.map, computers = 2})
	if problem:
		push_error(problem)
		quit(1)
		return
	var t := g.terrain()
	var info := g.ground_layers()
	var lights: Array = g.map_lights()
	var same := 0; var near := 0; var cells := 0; var far := 0
	var error := 0.0
	var old := 0.0; var now := 0.0; var texture := 0.0; var pixels := 0
	var dark := [0.0, 0.0, 0] # original and earlier formula where the texture is dark
	for cy in range(0, int(t.height) - 33, 32):
		for cx in range(0, int(t.width) - 33, 32):
			var mesh: ArrayMesh = g.ground_piece(cx, cy, 32)
			var a := mesh.surface_get_arrays(0)
			var tile: Image = g.terrain_image(cx, cy, 32, 16)
			for i in range(0, 1024, 7):
				# The four corners: smallest x and largest z, then around. Neighbouring cells share them, so they come from the triangles.
				var corners := {}
				for k in 6:
					var at: Vector3 = a[Mesh.ARRAY_VERTEX][a[Mesh.ARRAY_INDEX][i * 6 + k]]
					corners[Vector2(at.x, -at.z)] = a[Mesh.ARRAY_INDEX][i * 6 + k]
				var places := corners.keys()
				places.sort()
				var v: int = corners[places[0]]
				var v1: int = corners[places[2]]
				var v3: int = corners[places[1]]
				var c: Color = a[Mesh.ARRAY_COLOR][v] + a[Mesh.ARRAY_COLOR][v1] + a[Mesh.ARRAY_COLOR][corners[places[3]]] + a[Mesh.ARRAY_COLOR][v3]
				var layer: Image = info.images[a[Mesh.ARRAY_CUSTOM1][v * 4]]
				var size := layer.get_width()
				var uv: Vector2 = a[Mesh.ARRAY_TEX_UV][v3] # the corner with the smallest x and largest y of the map, where the picture of the cell starts
				var to: Vector2 = a[Mesh.ARRAY_TEX_UV][v1] - uv
				if absf(absf(to.x) * size - 32.0) > 0.1 or absf(absf(to.y) * size - 32.0) > 0.1:
					continue # stretched on a cliff
				var n: Vector3 = a[Mesh.ARRAY_NORMAL][v]
				var light: Vector3 = lights[0][0]
				for k in 3:
					light += lights[0][1 + k * 2] * clampf(-n.dot(lights[0][2 + k * 2]), 0.0, 1.0)
				light = light.clamp(Vector3.ZERO, Vector3.ONE)
				var x := i % 32; var y := i / 32
				for p: Vector2i in [Vector2i(3, 5), Vector2i(12, 9)]:
					var place := uv * size + Vector2(p) * 2.0
					var sum := Vector3.ZERO
					for q: Vector2i in [Vector2i(0, 0), Vector2i(1, 0), Vector2i(0, 1), Vector2i(1, 1)]:
						var s := layer.get_pixel(posmod(int(round(place.x)) + q.x, size), posmod(int(round(place.y)) + q.y, size))
						sum += Vector3(s.r, s.g, s.b) / 4
					var e := tile.get_pixel(x * 16 + p.x, (31 - y) * 16 + p.y)
					var engine := Vector3(e.r, e.g, e.b)
					if c.r + c.g == 0.0:
						cells += 1
						var d: float = (engine - sum).abs()[(engine - sum).abs().max_axis_index()]
						error = maxf(error, d)
						if d < 0.0079: same += 1
						elif d < 0.03: near += 1
						else:
							far += 1
							if far < 5: print("  different: cell %d,%d textures %d,%d engine %s ours %s uv %s" % [cx + x, cy + y, a[Mesh.ARRAY_CUSTOM1][v * 4], a[Mesh.ARRAY_CUSTOM1][v * 4 + 1], engine, sum, uv])
					for k in 3:
						var right := sum[k] * light[k]
						var was := Color(pow(Color(sum[k], 0, 0).srgb_to_linear().r * pow(light[k], 2.2), 1.0), 0, 0).linear_to_srgb().r
						texture += sum[k]; now += right; old += was; pixels += 1
						if sum[k] < 0.25:
							dark[0] += right; dark[1] += was; dark[2] += 1
	print("GROUND %s: %d textures, plain %d blended %d third %d stretched %d border %d" % [options.map, info.images.size(), info.plain, info.blended, info.third, info.stretched, info.edges])
	print("  plain pixels against the engine's: %d equal (2/255), %d near, %d different, most %.3f" % [same, near, far, error])
	print("  mean texture %.3f, original light formula %.3f, before %.3f; where the texture is dark %.3f, before %.3f (%d)" % [texture / pixels, now / pixels, old / pixels, dark[0] / maxi(dark[2], 1), dark[1] / maxi(dark[2], 1), dark[2]])
	print("  lights ground %s\n  lights objects %s" % [lights[0], lights[1]])
	quit()
