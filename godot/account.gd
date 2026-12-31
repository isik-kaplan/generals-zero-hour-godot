extends Node
# The player's account at the website: signing in through the player's own browser (OAuth with PKCE; this program holds no secret),
# tickets for the match server, and after a match its result and replay. The engine's side is ZheOnline in zhe_app.h.
const CLIENT := "coldwake-game"
const SITE := "https://coldwake.personal.isik-kaplan.com"
const OPEN := false # the website is not public yet: no button, no request; site=... works all the same
const SIGN_IN_SECONDS := 600 # long enough to make an account on the way
const REPORT_SECONDS := 86400 # the website takes no report after a day
const UPLOAD_NOTE := "New: your matches go to the website with your view: others can see your camera, mouse and clicks there. The button Upload changes that."
enum {GUEST, SIGNING_IN, SIGNED_IN}

var main: Node
var state := GUEST
var player := "" # the account's id and name
var player_name := ""
var uploads := 2 # after a match: 0 nothing, 1 the replay, 2 also what this player saw
var chosen := false # by the player; only then it is written down
var refresh := ""
var access := ""
var access_until := 0.0
var attempt := 0 # of signing in; another number: it was given up
var asked_for := "" # the connection of the last ticket
var asked_at := 0.0
var not_before := 0.0 # no ticket is asked for earlier
var reports_after := 0.0
var silent := false # the website gave no ticket, and the player knows
var playing := false
var busy := false
var waited := 0.0

func _ready() -> void:
	main = get_parent()
	var f := ConfigFile.new()
	f.load(file())
	chosen = f.has_section_key("settings", "upload")
	uploads = clampi(int(f.get_value("settings", "upload", 2)), 0, 2)
	var before := int(f.get_value("settings", "uploads", -1)) # up to 0.5.1; 1 stood there without a choice too
	if not chosen and before in [0, 2]:
		chosen = true
		uploads = before
	refresh = f.get_value("account", "refresh", "") if f.get_value("account", "site", "") == site() else ""
	if refresh:
		player = f.get_value("account", "player", "")
		player_name = f.get_value("account", "name", "")
		state = SIGNED_IN
	tell(UPLOAD_NOTE if state == SIGNED_IN and before == 1 and not chosen else "")
	if before >= 0 and refresh:
		save()

func file() -> String:
	return main.user_folder.path_join("account.cfg")

func outbox() -> String:
	return main.user_folder.path_join("outbox")

# Another website only for tests, and without encryption only on this computer.
func site() -> String:
	var s: String = main.options.get("site", SITE)
	var host := s.get_slice("://", 1).get_slice(":", 0)
	return s if s.begins_with("https://") or host == "localhost" or host.ends_with(".localhost") else SITE

func address(part: String) -> String:
	return site().replace("://", "://" + part + ".")

func tell(message := "") -> void:
	main.app.account(state, player_name, uploads, message)

func _process(delta: float) -> void:
	waited += delta
	if waited < 0.25:
		return
	waited = 0.0
	var online: Dictionary = main.app.online()
	playing = online.playing
	if online.has("key"):
		keep_report(online)
	if online.wish == 1:
		if state == GUEST:
			sign_in()
		elif state == SIGNED_IN:
			sign_out()
		else:
			attempt += 1
			state = GUEST
			tell("Not signed in.")
	elif online.wish == 2:
		uploads = (uploads + 1) % 3
		chosen = true
		save()
		tell()
	if state == SIGNED_IN and not busy and not playing:
		var now := Time.get_unix_time_from_system()
		busy = true
		if online.connection and now > not_before and (online.connection != asked_for or (online.known == 2 and now > asked_at + 30.0)):
			await get_ticket(online.connection)
		elif now > reports_after:
			await send_reports()
		busy = false

# ---- the file with the sign-in: for this user of the computer alone
func save() -> void:
	var f := ConfigFile.new()
	if chosen:
		f.set_value("settings", "upload", uploads)
	if refresh:
		for v: Array in [["site", site()], ["refresh", refresh], ["player", player], ["name", player_name]]:
			f.set_value("account", v[0], v[1])
	var fresh := file() + ".new"
	FileAccess.open(fresh, FileAccess.WRITE) # empty, until nobody else can read it
	if OS.get_name() == "Windows":
		var tools := OS.get_environment("SystemRoot") + "\\System32\\"
		var said := []
		OS.execute(tools + "whoami.exe", ["/user", "/fo", "csv", "/nh"], said) # "computer\\name","S-1-5-21-..."
		var id := "".join(said).strip_edges().get_slice("\",\"", 1).trim_suffix("\"")
		if id.begins_with("S-1-"):
			OS.execute(tools + "icacls.exe", [fresh.replace("/", "\\"), "/inheritance:r", "/grant:r", "*" + id + ":F"])
	else:
		FileAccess.set_unix_permissions(fresh, FileAccess.UNIX_READ_OWNER | FileAccess.UNIX_WRITE_OWNER)
	f.save(fresh)
	DirAccess.rename_absolute(fresh, file())

# ---- requests
# The answer: status (0: none came) and what its JSON holds. Godot loses a connection when it goes on from one address of a name to the next,
# so each address gets a request of its own; the certificate is still checked for the name.
func ask(url: String, headers: PackedStringArray, body: PackedByteArray) -> Dictionary:
	var place := url.get_slice("/", 2)
	var name := place.get_slice(":", 0)
	for type: IP.Type in [IP.TYPE_IPV4, IP.TYPE_IPV6]:
		var search := IP.resolve_hostname_queue_item(name, type)
		while IP.get_resolve_item_status(search) == IP.RESOLVER_STATUS_WAITING:
			await get_tree().create_timer(0.02).timeout
		var ip := IP.get_resolve_item_address(search) if IP.get_resolve_item_status(search) == IP.RESOLVER_STATUS_DONE else ""
		IP.erase_resolve_item(search)
		if ip.is_empty():
			continue
		var http := HTTPRequest.new()
		http.timeout = 30.0
		http.max_redirects = 0
		http.body_size_limit = 65536
		http.use_threads = true
		http.set_tls_options(TLSOptions.client(null, name))
		add_child(http)
		var answer := [HTTPRequest.RESULT_CANT_CONNECT, 0, [], PackedByteArray()]
		if http.request_raw(url.replace("//" + name, "//" + ("[%s]" % ip if ":" in ip else ip)), PackedStringArray(["Host: " + place]) + headers, HTTPClient.METHOD_POST, body) == OK:
			answer = await http.request_completed
		http.queue_free()
		if answer[0] == HTTPRequest.RESULT_CANT_CONNECT:
			continue
		if answer[0] != HTTPRequest.RESULT_SUCCESS:
			break
		var json := JSON.new()
		return {status = answer[1], json = json.data if json.parse(answer[3].get_string_from_utf8()) == OK and json.data is Dictionary else {}}
	return {status = 0, json = {}}

func form(url: String, fields: Dictionary) -> Dictionary:
	return await ask(url, ["Content-Type: application/x-www-form-urlencoded"], HTTPClient.new().query_string_from_dict(fields).to_utf8_buffer())

func take_tokens(json: Dictionary) -> bool:
	if not json.get("access_token") is String or not json.get("refresh_token") is String:
		return false
	access = json.access_token
	access_until = Time.get_unix_time_from_system() + float(json.get("expires_in", 0)) - 60.0
	refresh = json.refresh_token
	return true

# As the player, with a new access token when the old one is over. Only one at a time: a refresh token works once.
func ask_api(path: String, type: String, body: PackedByteArray) -> Dictionary:
	for again in 2:
		if not access or Time.get_unix_time_from_system() > access_until:
			var used := refresh
			var got := await form(address("auth") + "/o/token/", {grant_type = "refresh_token", client_id = CLIENT, refresh_token = used})
			if refresh != used: # signed out in the meantime
				if got.json.get("refresh_token") is String:
					revoke(got.json.refresh_token)
				return {status = 0, json = {}}
			if got.status == 400 or got.status == 401:
				forget()
				tell("The website has ended your sign-in. Please sign in again.")
				return {status = 0, json = {}}
			if got.status != 200 or not take_tokens(got.json):
				return {status = 0, json = {}}
			save()
		var answer := await ask(address("api") + "/v0/" + path + "/", ["Authorization: Bearer " + access, "Content-Type: " + type, "Idempotency-Key: " + uuid()], body)
		if answer.status != 401:
			return answer
		access = ""
	return {status = 401, json = {}}

func uuid() -> String:
	var h := Crypto.new().generate_random_bytes(16).hex_encode()
	return "-".join([h.substr(0, 8), h.substr(8, 4), "4" + h.substr(13, 3), "8" + h.substr(17, 3), h.substr(20)])

# ---- signing in and out
func random_text() -> String:
	return url64(Crypto.new().generate_random_bytes(32))

func url64(bytes: PackedByteArray) -> String:
	return Marshalls.raw_to_base64(bytes).replace("+", "-").replace("/", "_").trim_suffix("=")

func sign_in() -> void:
	attempt += 1
	var mine := attempt
	var door := TCPServer.new()
	if door.listen(0, "127.0.0.1") != OK:
		tell("Signing in is not possible: this computer lets no program listen for the browser's answer.")
		return
	state = SIGNING_IN
	var back := "http://127.0.0.1:%d/callback" % door.get_local_port()
	var secret := random_text()
	var mark := random_text()
	var url := address("auth") + "/o/authorize/?" + HTTPClient.new().query_string_from_dict({response_type = "code", client_id = CLIENT, redirect_uri = back, scope = "matches:play:online",
		state = mark, code_challenge = url64(secret.sha256_buffer()), code_challenge_method = "S256"})
	tell("Waiting for your browser: sign in on the page that has just opened there.")
	if main.options.has("script"): # tests never open the player's browser
		print("ACCOUNT open ", url)
	else:
		OS.shell_open(url)
	var answer := await wait_for_browser(door, mark, mine)
	door.stop()
	if mine != attempt:
		return
	come_forward()
	if not answer.get("code"):
		state = GUEST
		tell("Not signed in." if answer.has("error") else "Not signed in: no answer came from the browser.")
		return
	var got := await form(address("auth") + "/o/token/", {grant_type = "authorization_code", client_id = CLIENT, code = answer.code, redirect_uri = back, code_verifier = secret})
	if mine != attempt: # cancelled while the website answered
		if got.json.get("refresh_token") is String:
			revoke(got.json.refresh_token)
		return
	var ok: bool = got.status == 200 and take_tokens(got.json)
	if ok:
		save()
		ok = await get_ticket("0".repeat(16)) # for the name; it opens nothing
		if mine != attempt:
			return
	if not ok:
		if refresh:
			revoke(refresh)
		forget()
		tell("Not signed in: the website did not accept it. Please try again later.")
		return
	state = SIGNED_IN
	not_before = 0.0
	tell("Signed in as %s. A quick match against another signed-in player counts for your rating.%s" % [player_name, " Your matches go to the website%s; the button Upload changes that." % ["", " with your view"][uploads - 1] if uploads else ""])

# What the browser brings back: only the one request that knows the mark counts. Everything else is refused and changes nothing.
func wait_for_browser(door: TCPServer, mark: String, mine: int) -> Dictionary:
	var until := Time.get_ticks_msec() + SIGN_IN_SECONDS * 1000
	var visitors: Array[Dictionary] = []
	while Time.get_ticks_msec() < until and mine == attempt:
		await get_tree().create_timer(0.05).timeout
		while door.is_connection_available():
			visitors.append({peer = door.take_connection(), text = PackedByteArray(), until = Time.get_ticks_msec() + 10000})
			if visitors.size() > 16:
				visitors.pop_front() # which closes it
		for v: Dictionary in visitors.duplicate():
			var peer: StreamPeerTCP = v.peer
			peer.poll()
			var size := mini(peer.get_available_bytes(), 8193 - v.text.size()) if peer.get_status() == StreamPeerTCP.STATUS_CONNECTED else 0
			if size > 0:
				v.text.append_array(peer.get_data(size)[1])
			var text: String = v.text.get_string_from_ascii()
			if "\r\n\r\n" in text:
				var fields := read_answer(text, mark)
				answer_browser(peer, not fields.is_empty())
				visitors.erase(v)
				if fields:
					await get_tree().create_timer(0.3).timeout # the page has to get there
					return fields
			elif v.text.size() > 8192 or Time.get_ticks_msec() > v.until or peer.get_status() != StreamPeerTCP.STATUS_CONNECTED:
				peer.disconnect_from_host()
				visitors.erase(v)
	return {}

func read_answer(text: String, mark: String) -> Dictionary:
	var first := text.get_slice("\r\n", 0).split(" ")
	if first.size() != 3 or first[0] != "GET" or not first[1].begins_with("/callback?"):
		return {}
	var fields := {}
	for part in first[1].trim_prefix("/callback?").split("&"):
		fields[part.get_slice("=", 0)] = part.get_slice("=", 1).uri_decode()
	# The website says who answers; another website's answer is not ours.
	if fields.get("state", "") != mark or fields.get("iss", address("auth") + "/o").trim_suffix("/") != address("auth") + "/o" or not (fields.has("code") or fields.has("error")):
		return {}
	return fields

func answer_browser(peer: StreamPeerTCP, right: bool) -> void:
	var page := "<!doctype html><meta charset=utf-8><title>Coldwake</title><body style='background:#101418;color:#dde3e8;font:20px sans-serif;text-align:center;padding-top:30vh'>" + ("You can close this tab: the game goes on." if right else "This address belongs to the game Coldwake.")
	peer.put_data(("HTTP/1.1 %s\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %d\r\nContent-Security-Policy: default-src 'none'; style-src 'unsafe-inline'\r\nReferrer-Policy: no-referrer\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n%s" % ["200 OK" if right else "404 Not Found", page.length(), page]).to_ascii_buffer())

# Windows may refuse to change the window in front; then the button in the taskbar blinks.
func come_forward() -> void:
	if DisplayServer.get_name() == "headless":
		return
	if get_window().mode == Window.MODE_MINIMIZED:
		get_window().mode = Window.MODE_WINDOWED if main.options.has("window") or main.options.has("size") else Window.MODE_FULLSCREEN
	DisplayServer.window_move_to_foreground()
	if not DisplayServer.window_is_focused():
		DisplayServer.window_request_attention()

func revoke(token: String) -> bool:
	return (await form(address("auth") + "/o/revoke_token/", {client_id = CLIENT, token = token, token_type_hint = "refresh_token"})).status == 200

func forget() -> void:
	state = GUEST
	refresh = ""
	access = ""
	player = ""
	player_name = ""
	asked_for = ""
	save()
	main.app.ticket(PackedByteArray())

func sign_out() -> void:
	var token := refresh
	forget()
	tell("Signed out.")
	if not await revoke(token):
		tell("The website could not be reached: it still lists this game under your apps, where you can remove it.")

# ---- tickets for the match server
func get_ticket(connection: String) -> bool:
	asked_for = connection
	asked_at = Time.get_unix_time_from_system()
	var got := await ask_api("match-tickets", "application/json", JSON.stringify({connection = connection}).to_utf8_buffer())
	if refresh.is_empty() or got.status != 201 or not got.json.get("ticket") is String or not got.json.get("player") is String or not got.json.get("name") is String:
		if got.status in [400, 403]: # asking again changes nothing
			tell("The website gives this account no ticket for matches; look at your profile there.")
		else:
			asked_for = ""
			not_before = asked_at + 30.0
			if state == SIGNED_IN and not silent:
				silent = true
				tell("The website does not answer. Until it does, you play as a guest.")
		return false
	silent = false
	player = got.json.player
	if player_name != got.json.name:
		player_name = got.json.name
		save()
		if state == SIGNED_IN:
			tell()
	if connection.trim_prefix("0"):
		main.app.ticket(Marshalls.base64_to_raw(got.json.ticket))
	return true

# ---- results and replays: kept in a folder until the website has them
func keep_report(online: Dictionary) -> void:
	var name := outbox().path_join(online.key)
	if online.report.is_empty() or player.is_empty():
		for end in [".json", ".rep.gz", ".view"]:
			DirAccess.remove_absolute(name + end)
		return
	DirAccess.make_dir_recursive_absolute(outbox())
	if online.ended and uploads: # the website keeps the longest replay of a match
		var parts: Array = main.app.replay_parts(online.replay)
		var replay: PackedByteArray = parts[0]
		if replay.size() > 0 and replay.size() < 32 << 20:
			var packed := FileAccess.open(name + ".rep.gz", FileAccess.WRITE)
			if packed:
				packed.store_buffer(replay.compress(FileAccess.COMPRESSION_GZIP))
		var view: PackedByteArray = parts[1] # it is packed already
		if uploads == 2 and view.size() > 0 and view.size() <= 4 << 20:
			var copy := FileAccess.open(name + ".view", FileAccess.WRITE)
			if copy:
				copy.store_buffer(view)
	var f := FileAccess.open(name + ".json", FileAccess.WRITE)
	if f:
		f.store_string(JSON.stringify({player = player, saved = Time.get_unix_time_from_system(), ended = online.ended, report = online.report}))

# After every match, and at the next start for a match that this program did not see to its end: until 150 seconds later the player can go back into it.
func send_reports() -> void:
	reports_after = Time.get_unix_time_from_system() + 2.0
	for entry in DirAccess.get_files_at(outbox()) if DirAccess.dir_exists_absolute(outbox()) else PackedStringArray():
		if not entry.ends_with(".json"):
			continue
		var name := outbox().path_join(entry.trim_suffix(".json"))
		var kept: Variant = JSON.parse_string(FileAccess.get_file_as_string(name + ".json"))
		var age: float = Time.get_unix_time_from_system() - float(kept.saved) if kept is Dictionary and kept.has_all(["player", "saved", "ended", "report"]) else INF
		var done: bool = age > REPORT_SECONDS
		if not done and (kept.player != player or (not kept.ended and age < 150.0)):
			continue
		if not done:
			var got := await ask_api("match-reports", "application/json", kept.report.to_utf8_buffer())
			done = final(got)
			if got.status == 201 and got.json.get("id") is String:
				for file: Array in [["replays", ".rep.gz"], ["replay-views", ".view"]]:
					if done and FileAccess.file_exists(name + file[1]):
						var sent := {status = 0, json = {}} if playing else await upload(file[0], got.json.id, name + file[1])
						done = final(sent)
						if sent.status == 409 and age < 600.0 and "no_replay" in JSON.stringify(sent.json):
							done = false # the other player's game may still be sending the replay
		if playing:
			return
		if not done:
			reports_after = Time.get_unix_time_from_system() + 60.0
			return
		for end in [".json", ".rep.gz", ".view"]:
			DirAccess.remove_absolute(name + end)

# Nothing would change by asking again.
func final(got: Dictionary) -> bool:
	return got.status in [201, 400, 403, 404, 409, 413]

func upload(path: String, match_id: String, from: String) -> Dictionary:
	var edge := Crypto.new().generate_random_bytes(16).hex_encode()
	var body := ("--%s\r\nContent-Disposition: form-data; name=\"match\"\r\n\r\n%s\r\n--%s\r\nContent-Disposition: form-data; name=\"file\"; filename=\"replay.gz\"\r\nContent-Type: application/gzip\r\n\r\n" % [edge, match_id, edge]).to_utf8_buffer()
	body.append_array(FileAccess.get_file_as_bytes(from))
	body.append_array(("\r\n--%s--\r\n" % edge).to_utf8_buffer())
	return await ask_api(path, "multipart/form-data; boundary=" + edge, body)
