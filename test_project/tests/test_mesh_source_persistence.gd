extends SceneTree
# Mesh Source persistence: converted chunks save as ordinary Voxel Chunks and a saved
# copy wins over the Terrain Mesh Set's mesh on load; untouched Mesh Chunks are never
# saved and load from the set.  Uses the in-memory metadata store (no database).
#
# Run: godot --headless --path test_project --script res://tests/test_mesh_source_persistence.gd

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

func make_set() -> Resource:
	var mesh_set: Resource = ClassDB.instantiate("TerrainMeshSet")
	mesh_set.call("set_chunk_mesh", Vector3i(0, 0, 0), make_box(Vector3(2, 2, 2), Vector3(14, 14, 14)))
	mesh_set.call("set_chunk_mesh", Vector3i(1, 0, 0), make_box(Vector3(2, 2, 2), Vector3(14, 14, 14)))
	mesh_set.call("set_chunk_mesh", Vector3i(4, 0, 4), make_box(Vector3(2, 2, 2), Vector3(14, 14, 14)))
	return mesh_set

func make_terrain(mesh_set: Resource, world_id: String) -> Node3D:
	var terrain: Node3D = ClassDB.instantiate("Terrain")
	terrain.set("chunk_size", CS)
	terrain.set("chunk_source", 1)
	terrain.set("terrain_mesh_set", mesh_set)
	terrain.set("world_metadata_node_path", NodePath("/root/Meta"))
	if world_id != "":
		terrain.set("world_id", world_id)
	return terrain

func _initialize() -> void:
	var meta: Node = ClassDB.instantiate("WorldMetadataNode")
	meta.name = "Meta"
	root.add_child(meta)

	var mesh_set := make_set()

	# --- Session 1: edit chunk A, then leave the tree (flushes dirty chunks). ---
	var t1 := make_terrain(mesh_set, "")
	root.add_child(t1)
	await t1.terrain_ready
	var world_id: String = t1.get("world_id")
	check(world_id != "", "a world was resolved or created for persistence")

	var a1: Node = t1.get_node("ChunkContainer/Chunk_0_0_0_0")
	t1.call("modify_sphere", Vector3(8.5, 8.5, 8.5), 3.0, 0, 1)
	check(not a1.call("is_mesh_chunk"), "session 1: chunk A converted by the edit")
	var edited: PackedByteArray = a1.get("density_data")
	check(edited[8 + 8 * CS + 8 * CS * CS] == 0, "session 1: the dug voxel is air")

	root.remove_child(t1)   # leaving the tree flushes dirty chunks
	t1.queue_free()
	await process_frame

	var saved: Array = meta.call("list_chunks_for_world", world_id)
	check(saved.size() == 1, "only the converted chunk was saved (got %d)" % saved.size())

	# --- Session 2: same set, same world.  The saved copy must win. ---
	var t2 := make_terrain(mesh_set, world_id)
	root.add_child(t2)
	await t2.terrain_ready

	var a2: Node = t2.get_node("ChunkContainer/Chunk_0_0_0_0")
	var c2: Node = t2.get_node("ChunkContainer/Chunk_0_1_0_0")
	var far2: Node = t2.get_node("ChunkContainer/Chunk_0_4_0_4")

	check(not a2.call("is_mesh_chunk"), "session 2: chunk A loads as a Voxel Chunk from the saved copy")
	check(a2.get("density_data") == edited, "session 2: the edit survived the reload")
	check(c2.call("is_mesh_chunk"), "session 2: untouched chunk C loads from the set")
	check(far2.call("is_mesh_chunk"), "session 2: untouched far chunk loads from the set")
	check(c2.call("has_sampling_grid"), "session 2: C (next to a loaded voxel chunk) has a sampling grid")
	check(not far2.call("has_sampling_grid"), "session 2: the far chunk needs no grid")

	# Loading must not mark anything dirty: leaving again saves nothing new.
	root.remove_child(t2)
	t2.queue_free()
	await process_frame
	check((meta.call("list_chunks_for_world", world_id) as Array).size() == 1,
		"still exactly one saved chunk; Mesh Chunks are never saved")

	if failures > 0:
		quit(1)
		return
	print("PASS: Mesh Source persistence")
	quit(0)
