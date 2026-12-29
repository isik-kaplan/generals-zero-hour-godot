extends SceneTree
# Where rows of terrain texture belong together, the step across a cell border is as small as inside a cell.
func _init() -> void:
	var g := ZeroHour.new()
	var root := ProjectSettings.globalize_path("res://").path_join("..").simplify_path()
	g.start(root + "/run/", root + "/run/ZH_Generals/", root + "/out/godot-user", "Maps\\Alpine Assault.map", 2, 1)
	for px: int in [8, 16, 32]:
		var im: Image = g.terrain_image(150, 150, 32, px)
		var n := 32 * px
		var d := im.get_data()
		var res := []
		for axis in 2:
			var edge := 0.0; var inner := 0.0; var ne := 0; var ni := 0
			for a in range(1, n):
				var sum := 0.0
				for b in range(0, n, 3):
					var p: int = ((a * n + b) if axis == 0 else (b * n + a)) * 3 + 1
					var q: int = p - (n * 3 if axis == 0 else 3)
					sum += absi(d[p] - d[q])
				if a % px == 0: edge += sum; ne += 1
				else: inner += sum; ni += 1
			res.append("%s border/inside %.2f" % ["rows" if axis == 0 else "columns", (edge / ne) / (inner / ni)])
		print("SEAM px=%d %s" % [px, res])
	quit()
