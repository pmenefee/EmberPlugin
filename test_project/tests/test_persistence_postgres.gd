extends SceneTree
# Voxel persistence against the REAL Postgres database (not the in-memory fallback).
#
# Session 1: create a brand-new world (never touches existing worlds), edit a chunk,
#            leave the tree (flushes dirty chunks).
# Check:     a second WorldMetadataNode (no shared in-memory state) sees the chunk in Postgres.
# Session 2: new Terrain on the same world loads the saved chunk; the edit survived.
#
# Needs the docker DB running (docker compose up -d).  Credentials come from the env vars
# EMBER_DB_HOST / _PORT / _NAME / _USER / _PASSWORD, falling back to the POSTGRES_* values
# in the repo's docker-compose.yml.
#
# Each run creates one new world (plus its edited chunk) in the dev database; existing worlds
# are never touched.  Nothing is deleted - see the cleanup SQL printed on success.
#
# Run: godot --headless --path test_project --script res://tests/test_persistence_postgres.gd
# Exit code: 0 pass, 1 test failure, 2 database not reachable.

const CS := 16

var failures := 0

func check(cond: bool, msg: String) -> void:
	if not cond:
		failures += 1
		push_error("FAIL: " + msg)

func fail_setup(msg: String) -> void:
	push_error("SETUP: " + msg)
	quit(2)

# ── Config ────────────────────────────────────────────────────────────────────

func compose_values() -> Dictionary:
	var out := {}
	var path := ProjectSettings.globalize_path("res://").path_join("../docker-compose.yml").simplify_path()
	if not FileAccess.file_exists(path):
		return out
	for line in FileAccess.get_file_as_string(path).split("\n"):
		var s := line.strip_edges()
		for key in ["POSTGRES_USER", "POSTGRES_PASSWORD", "POSTGRES_DB"]:
			if s.begins_with(key + ":"):
				out[key] = s.substr(key.length() + 1).strip_edges().trim_prefix("\"").trim_suffix("\"")
	return out

func env_or(name: String, fallback: String) -> String:
	var v := OS.get_environment(name)
	return v if v != "" else fallback

func make_meta(node_name: String) -> Node:
	var c := compose_values()
	var meta: Node = ClassDB.instantiate("WorldMetadataNode")
	meta.name = node_name
	meta.set("db_host", env_or("EMBER_DB_HOST", "localhost"))
	meta.set("db_port", env_or("EMBER_DB_PORT", "5432"))
	meta.set("db_name", env_or("EMBER_DB_NAME", c.get("POSTGRES_DB", "ember_db")))
	meta.set("db_user", env_or("EMBER_DB_USER", c.get("POSTGRES_USER", "ember_app")))
	meta.set("db_password", env_or("EMBER_DB_PASSWORD", c.get("POSTGRES_PASSWORD", "")))
	root.add_child(meta)
	return meta

func make_terrain(world_id: String) -> Node3D:
	var terrain: Node3D = ClassDB.instantiate("Terrain")
	terrain.set("width", 2)
	terrain.set("height", 2)
	terrain.set("depth", 2)
	terrain.set("seed", int(Time.get_ticks_usec() % 1000000))   # fresh world each run
	terrain.set("world_metadata_node_path", NodePath("/root/MetaA"))
	if world_id != "":
		terrain.set("world_id", world_id)
	return terrain

func _count_diff(a: PackedByteArray, b: PackedByteArray) -> int:
	var n := 0
	for i in mini(a.size(), b.size()):
		if a[i] != b[i]:
			n += 1
	return n

func find_chunk(terrain: Node, cx: int, cy: int, cz: int) -> Node:
	for c in terrain.get_node("ChunkContainer").get_children():
		if c.has_method("get_chunk_pos_x") \
				and c.call("get_chunk_pos_x") == cx \
				and c.call("get_chunk_pos_y") == cy \
				and c.call("get_chunk_pos_z") == cz:
			return c
	return null

# ── Test ──────────────────────────────────────────────────────────────────────

func _initialize() -> void:
	var meta_a := make_meta("MetaA")
	if not meta_a.call("is_postgres_runtime_enabled"):
		fail_setup("this plugin build has no libpq; Postgres persistence cannot be tested")
		return
	var ping = meta_a.call("ping_metadata")
	print("ping_metadata: ", ping)
	# A trivial real round-trip: listing worlds must work without recording an error.
	meta_a.call("list_world_ids")
	var err: Dictionary = meta_a.call("get_last_error")
	if not err.is_empty():
		fail_setup("database not reachable: %s" % str(err))
		return

	# --- Session 1: brand-new world, edit chunk (0,0,0), leave the tree. ---
	# Terrain adopts the first existing world when world_id is empty, so create our own.
	var created: Dictionary = meta_a.call("create_world", 1, 2, 2, 2)
	var world_id: String = str(created.get("id", ""))
	if world_id == "":
		fail_setup("could not create a test world: %s" % str(meta_a.call("get_last_error")))
		return
	print("world_id: ", world_id)

	var t1 := make_terrain(world_id)
	root.add_child(t1)
	await t1.terrain_ready
	await process_frame     # terrain_ready can fire inside add_child; let the tree settle
	check(t1.get("world_id") == world_id, "session 1: Terrain is using the test world")

	var a1 := find_chunk(t1, 0, 0, 0)
	check(a1 != null, "session 1: chunk (0,0,0) exists")
	if a1 == null:
		quit(1)
		return

	var before: PackedByteArray = (a1.get("density_data") as PackedByteArray).duplicate()
	var centre := Vector3(8.5, 8.5, 8.5)
	t1.call("modify_sphere", centre, 3.0, 0, 1)            # dig
	if (a1.get("density_data") as PackedByteArray) == before:
		t1.call("modify_sphere", centre, 3.0, 255, 1)      # already air there: build instead
	var edited: PackedByteArray = (a1.get("density_data") as PackedByteArray).duplicate()
	check(edited != before, "session 1: the edit changed the chunk's density data")

	root.remove_child(t1)    # leaving the tree flushes dirty chunks
	t1.queue_free()
	await process_frame

	# --- The row must be in Postgres, not just in MetaA's memory. ---
	var meta_b := make_meta("MetaB")
	var saved: Array = meta_b.call("list_chunks_for_world", world_id)
	check(saved.size() >= 1, "Postgres holds the edited chunk (independent connection saw %d)" % saved.size())
	var row: Dictionary = meta_b.call("get_chunk", world_id, 0, 0, 0, 0)
	check(not row.is_empty(), "get_chunk(0,0,0,lod 0) returns a row from Postgres")

	# --- Session 2: same world, new Terrain.  The saved copy must be loaded. ---
	var t2 := make_terrain(world_id)
	root.add_child(t2)
	await t2.terrain_ready
	await process_frame
	check(t2.get("world_id") == world_id, "session 2: reused the same world")

	var a2 := find_chunk(t2, 0, 0, 0)
	check(a2 != null, "session 2: chunk (0,0,0) exists")
	if a2 != null:
		var loaded: PackedByteArray = a2.get("density_data")
		check(loaded == edited, "session 2: the edit survived the reload")
		if loaded != edited:
			var row_d = row.get("density_data", PackedByteArray())
			print("DIAG sizes: before=%d edited=%d loaded=%d row=%d" % [before.size(), edited.size(), loaded.size(), (row_d as PackedByteArray).size() if row_d is PackedByteArray else -1])
			print("DIAG loaded==before: ", loaded == before, "  row==edited: ", row_d == edited, "  row==before: ", row_d == before)
			var d_edit := 0
			var d_before := 0
			for i in mini(loaded.size(), edited.size()):
				if loaded[i] != edited[i]: d_edit += 1
				if i < before.size() and loaded[i] != before[i]: d_before += 1
			print("DIAG bytes differing: loaded vs edited=%d, loaded vs before=%d, edited vs before=%d" % [d_edit, d_before, _count_diff(edited, before)])
			print("DIAG row keys: ", row.keys())
			var as_text: String = (row_d as PackedByteArray).get_string_from_ascii()
			print("DIAG row prefix: '%s'" % as_text.substr(0, 12))
			if as_text.begins_with("\\x"):
				var decoded := as_text.substr(2).hex_decode()
				print("DIAG hex-decoded row == edited: ", decoded == edited, "  (size %d)" % decoded.size())

	# Loading must not dirty anything: leaving again must not add rows.
	var count_before := (meta_b.call("list_chunks_for_world", world_id) as Array).size()
	root.remove_child(t2)
	t2.queue_free()
	await process_frame
	var count_after := (meta_b.call("list_chunks_for_world", world_id) as Array).size()
	check(count_after == count_before,
		"unedited reload saved nothing new (%d -> %d rows)" % [count_before, count_after])

	print("cleanup: delete from chunks where world_id='%s'; delete from worlds where id='%s';" % [world_id, world_id])
	if failures > 0:
		quit(1)
		return
	print("PASS: Postgres persistence (world %s)" % world_id)
	quit(0)
