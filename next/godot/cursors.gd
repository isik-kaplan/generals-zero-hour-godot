extends RefCounted
# The game's animated mouse cursors (.ani files: a RIFF container with a .cur image for each step).
var all := {} # name -> {frames: [{texture, spot}], steps: [frame], times: [ms]}
var shown := ""
var frame := -1

func add(name: String, data: PackedByteArray) -> void:
	var images := []
	var order := []
	var rates := []
	var rate := 6
	var at := 12
	while at + 8 <= data.size():
		var kind := data.slice(at, at + 4).get_string_from_ascii()
		var length := data.decode_u32(at + 4)
		var start := at + 8
		if kind == "LIST":
			at += 12 # look inside
			continue
		if kind == "anih":
			rate = data.decode_u32(start + 28)
		elif kind == "rate" or kind == "seq ":
			for i in length / 4:
				(rates if kind == "rate" else order).append(data.decode_u32(start + i * 4))
		elif kind == "icon":
			images.append(read_cursor(data.slice(start, start + length)))
		at = start + length + (length & 1)
	if images.is_empty() or images.has(null):
		print("cursor cannot be read: ", name)
		return
	if order.is_empty():
		order = range(images.size())
	var times := []
	for i in order.size():
		times.append((rates[i] if i < rates.size() else rate) * 1000.0 / 60.0)
	all[name] = {frames = images, steps = order, times = times}

func read_cursor(d: PackedByteArray) -> Variant:
	var spot := Vector2(d.decode_u16(10), d.decode_u16(12))
	var at := d.decode_u32(18)
	if d.decode_u32(at) != 40:
		return null
	var width := d.decode_s32(at + 4)
	var height := d.decode_s32(at + 8) / 2
	var bits := d.decode_u16(at + 14)
	var used := d.decode_u32(at + 32)
	var palette := at + 40
	var colors := (used if used else 1 << bits) if bits <= 8 else 0
	var pixels := palette + colors * 4
	var row := (width * bits + 31) / 32 * 4
	var mask := pixels + row * height
	var mask_row := (width + 31) / 32 * 4
	var image := Image.create(width, height, false, Image.FORMAT_RGBA8)
	for y in height:
		for x in width:
			var p := pixels + (height - 1 - y) * row
			var c := Color.BLACK
			if bits <= 8:
				var index := (d[p + x * bits / 8] >> (8 - bits - (x * bits) % 8)) & ((1 << bits) - 1)
				var e := palette + index * 4
				c = Color8(d[e + 2], d[e + 1], d[e])
			else:
				var e := p + x * bits / 8
				c = Color8(d[e + 2], d[e + 1], d[e], d[e + 3] if bits == 32 else 255)
			if bits < 32 and d[mask + (height - 1 - y) * mask_row + x / 8] >> (7 - x % 8) & 1:
				c.a = 0
			image.set_pixel(x, y, c)
	return {texture = ImageTexture.create_from_image(image), spot = spot}

func show(name: String) -> void:
	if not all.has(name):
		return
	var c: Dictionary = all[name]
	var total := 0.0
	for t: float in c.times:
		total += t
	var now := fmod(Time.get_ticks_msec(), maxf(total, 1.0))
	var step := 0
	while step + 1 < c.times.size() and now >= c.times[step]:
		now -= c.times[step]
		step += 1
	var wanted: int = c.steps[step]
	if name == shown and wanted == frame:
		return
	shown = name
	frame = wanted
	Input.set_custom_mouse_cursor(c.frames[wanted].texture, Input.CURSOR_ARROW, c.frames[wanted].spot)
