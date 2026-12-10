extends SceneTree
# Mesh Source validation: warning-only checks that the Terrain Mesh Set assembly is
# watertight and that adjacent meshes' boundary vertices coincide.  Never rejects.
#
# Run: godot --headless --path test_project --script res://tests/test_mesh_source_validation.gd

const CS := 8

var failures := 0

func check(cond: bool, msg: String) -> void:
	if not cond:
		failures += 1
		push_error("FAIL: " + msg)

# A box whose -x and/or +x faces can be left off, so halves can meet at a chunk border.
func make_box(lo: Vector3, hi: Vector3, neg_x := true, pos_x := true) -> ArrayMesh:
	var c := [
		Vector3(lo.x, lo.y, lo.z), Vector3(hi.x, lo.y, lo.z), Vector3(hi.x, lo.y, hi.z), Vector3(lo.x, lo.y, hi.z),
		Vector3(lo.x, hi.y, lo.z), Vector3(hi.x, hi.y, lo.z), Vector3(hi.x, hi.y, hi.z), Vector3(lo.x, hi.y, hi.z)]
	var quads := [[0, 1, 2, 3], [4, 5, 6, 7], [0, 1, 5, 4], [3, 2, 6, 7]]
	if neg_x:
		quads.append([0, 3, 7, 4])
	if pos_x:
		quads.append([1, 2, 6, 5])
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

func make_terrain(mesh_set: Resource) -> Node3D:
	var terrain: Node3D = ClassDB.instantiate("Terrain")
	terrain.set("chunk_size", CS)
	terrain.set("chunk_source", 1)
	terrain.set("terrain_mesh_set", mesh_set)
	return terrain

func _initialize() -> void:
	# 1. A good set: two halves meeting at the x=8 chunk border with coincident vertices.
	var good: Resource = ClassDB.instantiate("TerrainMeshSet")
	good.call("set_chunk_mesh", Vector3i(0, 0, 0), make_box(Vector3(0, 0, 0), Vector3(8, 8, 8), true, false))
	good.call("set_chunk_mesh", Vector3i(1, 0, 0), make_box(Vector3(0, 0, 0), Vector3(8, 8, 8), false, true))
	var t_good := make_terrain(good)
	root.add_child(t_good)
	await t_good.terrain_ready
	var r_good: Dictionary = t_good.call("validate_mesh_set")
	check(r_good["watertight"] == true, "good set is watertight")
	check(r_good["open_edges"] == 0, "good set has no open edges")

	# 2. Mismatched border: the right half is shifted 0.05 on y, so its boundary
	#    vertices do not coincide with the left half's.  Still loads; only warns.
	var bad_border: Resource = ClassDB.instantiate("TerrainMeshSet")
	bad_border.call("set_chunk_mesh", Vector3i(0, 0, 0), make_box(Vector3(0, 0, 0), Vector3(8, 8, 8), true, false))
	bad_border.call("set_chunk_mesh", Vector3i(1, 0, 0), make_box(Vector3(0, 0.05, 0), Vector3(8, 8.05, 8), false, true))
	var t_border := make_terrain(bad_border)
	root.add_child(t_border)
	await t_border.terrain_ready
	var r_border: Dictionary = t_border.call("validate_mesh_set")
	check(r_border["watertight"] == false, "mismatched border is reported as not watertight")
	check(r_border["border_open_edges"] > 0 and r_border["border_open_edges"] == r_border["open_edges"],
		"every open edge is a chunk-border mismatch")
	check((r_border["samples"] as PackedVector3Array).size() > 0, "samples point at the problem")
	var names: Array = []
	for c in t_border.get_node("ChunkContainer").get_children():
		names.append(String(c.name))
	names.sort()
	check(names == ["Chunk_0_0_0_0", "Chunk_0_1_0_0"], "validation never blocks loading")

	# 3. An open mesh (one face missing) inside a chunk.
	var open_set: Resource = ClassDB.instantiate("TerrainMeshSet")
	open_set.call("set_chunk_mesh", Vector3i(0, 0, 0), make_box(Vector3(2, 2, 2), Vector3(6, 6, 6), true, false))
	var t_open := make_terrain(open_set)
	root.add_child(t_open)
	await t_open.terrain_ready
	var r_open: Dictionary = t_open.call("validate_mesh_set")
	check(r_open["watertight"] == false and r_open["open_edges"] == 4, "open box has 4 open edges, got %s" % [r_open["open_edges"]])
	check(r_open["border_open_edges"] == 0, "the open edges are inside the chunk, not on a border")

	# 4. No mesh set at all: nothing to complain about.
	var t_none: Node3D = ClassDB.instantiate("Terrain")
	var r_none: Dictionary = t_none.call("validate_mesh_set")
	check(r_none["watertight"] == true, "no set means nothing to validate")
	t_none.free()

	if failures > 0:
		quit(1)
		return
	print("PASS: Mesh Source validation")
	quit(0)
