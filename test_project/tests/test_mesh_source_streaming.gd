extends SceneTree
# Mesh Source, streaming mode: only assigned chunks near the player exist; they load
# and unload as the player moves; unassigned coordinates are never created; stream
# height is ignored; an edited chunk is saved on unload and wins on reload.
#
# Run: godot --headless --path test_project --script res://tests/test_mesh_source_streaming.gd

const CS := 16

var failures := 0

func check(cond: bool, msg: String) -> void:
	if not cond:
		failures += 1
		push_error("FAIL: " + msg)

func make_box(lo: Vector3, hi: Vector3) -> ArrayMesh:
	var c := [
		Vector3(lo.x, lo.y, lo.z), Vector3(hi.x, lo.y, lo.z), Vector3(hi.x, lo.y, hi.z), Vector3(lo.x, lo.y, hi.z),
		Vector3(lo.x, hi.y, lo.z), Vector3(hi.x, hi.y, lo.z), Vector3(hi.x, hi.y, hi.z), Vector3(lo.x, hi.y, hi.z)]
	var quads := [[0, 1, 2, 3], [4, 5, 6, 7], [0, 1, 5, 4], [3, 2, 6, 7], [0, 3, 7, 4], [1, 2, 6, 5]]
	var verts := PackedVector3Array()
	for q in quads:
		for i in [0, 1, 2, 0, 2, 3]:
			verts.append(c[q[i]])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return mesh

func chunk_names(terrain: Node) -> Array:
	var names: Array = []
	for c in terrain.get_node("ChunkContainer").get_children():
		if not c.is_queued_for_deletion():
			names.append(String(c.name))
	names.sort()
	return names

func settle() -> void:
	for i in 4:
		await process_frame

func _initialize() -> void:
	var meta: Node = ClassDB.instantiate("WorldMetadataNode")
	meta.name = "Meta"
	root.add_child(meta)
	var player := Node3D.new()
	player.name = "Player"
	player.position = Vector3(8, 0, 8)
	root.add_child(player)

	var mesh_set: Resource = ClassDB.instantiate("TerrainMeshSet")
	for coord in [Vector3i(0, 0, 0), Vector3i(1, 0, 0), Vector3i(2, 0, 0), Vector3i(3, 0, 0),
			Vector3i(1, 3, 0), Vector3i(12, 0, 0), Vector3i(13, 0, 0)]:
		mesh_set.call("set_chunk_mesh", coord, make_box(Vector3(2, 2, 2), Vector3(14, 14, 14)))

	var terrain: Node3D = ClassDB.instantiate("Terrain")
	terrain.set("chunk_size", CS)
	terrain.set("chunk_source", 1)
	terrain.set("terrain_mesh_set", mesh_set)
	terrain.set("streaming_mode", true)
	terrain.set("player_path", NodePath("/root/Player"))
	terrain.set("lod_0_radius", 40.0)
	terrain.set("stream_height_chunks", 1)     # must be ignored by the Mesh Source
	terrain.set("stream_update_threshold", 8.0)
	terrain.set("world_metadata_node_path", NodePath("/root/Meta"))
	root.add_child(terrain)
	await terrain.terrain_ready
	await settle()

	# 1. Start: assigned chunks within 40 of the player (XZ), at any height.
	check(chunk_names(terrain) == ["Chunk_0_0_0_0", "Chunk_0_1_0_0", "Chunk_0_1_3_0", "Chunk_0_2_0_0"],
		"initial chunks are the assigned ones near the player, got %s" % [chunk_names(terrain)])
	var world_id: String = terrain.get("world_id")

	# 2. Edit chunk (0,0,0): it converts and becomes dirty.
	var a: Node = terrain.get_node("ChunkContainer/Chunk_0_0_0_0")
	terrain.call("modify_sphere", Vector3(8.5, 8.5, 8.5), 3.0, 0, 1)
	check(not a.call("is_mesh_chunk"), "chunk (0,0,0) converted by the edit")
	var edited: PackedByteArray = a.get("density_data")

	# 3. Walk far away: the near chunks unload, the far assigned chunks load.
	player.global_position = Vector3(200, 0, 8)
	await settle()
	check(chunk_names(terrain) == ["Chunk_0_12_0_0", "Chunk_0_13_0_0"],
		"far chunks loaded and near chunks unloaded, got %s" % [chunk_names(terrain)])
	check((meta.call("list_chunks_for_world", world_id) as Array).size() == 1,
		"the edited chunk was saved when it unloaded; authored chunks were not")

	# 4. Walk back: the saved copy wins over the authored mesh.
	player.global_position = Vector3(8, 0, 8)
	await settle()
	check(chunk_names(terrain) == ["Chunk_0_0_0_0", "Chunk_0_1_0_0", "Chunk_0_1_3_0", "Chunk_0_2_0_0"],
		"near chunks are back, got %s" % [chunk_names(terrain)])
	var back: Node = terrain.get_node("ChunkContainer/Chunk_0_0_0_0")
	check(not back.call("is_mesh_chunk"), "reloaded chunk (0,0,0) is the saved Voxel Chunk")
	check(back.get("density_data") == edited, "the edit survived unload and reload")
	check(terrain.get_node("ChunkContainer/Chunk_0_1_0_0").call("is_mesh_chunk"),
		"untouched chunk reloads from the set")

	if failures > 0:
		quit(1)
		return
	print("PASS: Mesh Source streaming")
	quit(0)
