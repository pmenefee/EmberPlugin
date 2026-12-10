extends SceneTree
# Mesh Source: a converted Voxel Chunk next to an authored Mesh Chunk must see the
# neighbour's real density at the border (no phantom wall), while the neighbour keeps
# rendering its authored mesh.  Neighbour sampling grids are lazy and cached: only
# chunks bordering a converted chunk get one.
#
# Run: godot --headless --path test_project --script res://tests/test_mesh_source_seams.gd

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

func collision_faces(chunk: Node) -> PackedVector3Array:
	var shape: Shape3D = chunk.get_node("CollisionBody/CollisionShape").shape
	return shape.get_faces() if shape != null else PackedVector3Array()

# Triangles that lie in the strip x in [15, 16] and face along +/-X: the wall Marching
# Cubes puts on a chunk's +X face when the neighbour is wrongly treated as air.
func count_border_walls(chunk: Node) -> int:
	var faces := collision_faces(chunk)
	var walls := 0
	for i in range(0, faces.size(), 3):
		var a := faces[i]
		var b := faces[i + 1]
		var c := faces[i + 2]
		if a.x < 15.0 or b.x < 15.0 or c.x < 15.0:
			continue
		var n := (b - a).cross(c - a)
		if n.length() > 0.0001 and absf(n.normalized().x) > 0.9:
			walls += 1
	return walls

func _initialize() -> void:
	var mesh_set: Resource = ClassDB.instantiate("TerrainMeshSet")
	# Rock block crossing the x=16 chunk border; its shell is authored on chunk A.
	mesh_set.call("set_chunk_mesh", Vector3i(0, 0, 0), make_box(Vector3(8, 2, 2), Vector3(24, 10, 10)))
	# Chunk B holds only a small, unrelated closed box away from the rock.
	mesh_set.call("set_chunk_mesh", Vector3i(1, 0, 0), make_box(Vector3(12, 12, 12), Vector3(15, 15, 15)))
	# A far-away control chunk that nothing ever touches.
	mesh_set.call("set_chunk_mesh", Vector3i(6, 0, 6), make_box(Vector3(2, 2, 2), Vector3(6, 6, 6)))

	var terrain: Node3D = ClassDB.instantiate("Terrain")
	terrain.set("chunk_size", CS)
	terrain.set("chunk_source", 1)
	terrain.set("terrain_mesh_set", mesh_set)
	root.add_child(terrain)
	await terrain.terrain_ready

	var container: Node = terrain.get_node("ChunkContainer")
	var a: Node = container.get_node("Chunk_0_0_0_0")
	var b: Node = container.get_node("Chunk_0_1_0_0")
	var far: Node = container.get_node("Chunk_0_6_0_6")

	check(not b.call("has_sampling_grid"), "no sampling grid exists before any conversion")
	var b_faces_before := hash(collision_faces(b))

	# Dig into A (its rock, far from the border): A converts.
	terrain.call("modify_sphere", Vector3(10.5, 5.5, 5.5), 1.2, 0, 1)
	check(not a.call("is_mesh_chunk"), "chunk A converted")

	check(b.call("is_mesh_chunk"), "neighbour B still renders its authored mesh")
	check(hash(collision_faces(b)) == b_faces_before, "neighbour B's collision is untouched")
	check(b.call("has_sampling_grid"), "neighbour B got a sampling grid")
	check(not far.call("has_sampling_grid"), "a chunk that borders no converted chunk gets no grid")

	# The rock runs on into B, so A's +X face must be open, not walled off.
	var da: PackedByteArray = a.get("density_data")
	check(da[15 + 5 * CS + 5 * CS * CS] == 255, "A's border voxel is solid rock")
	check(count_border_walls(a) == 0, "no phantom wall on A's +X face (neighbour density is real)")

	# Editing again must not discard or duplicate the cached grid.
	terrain.call("modify_sphere", Vector3(10.5, 5.5, 5.5), 0.6, 0, 1)
	check(b.call("has_sampling_grid"), "the grid stays cached")

	if failures > 0:
		quit(1)
		return
	print("PASS: Mesh Source seams")
	quit(0)
