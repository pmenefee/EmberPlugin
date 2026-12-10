extends SceneTree
# Mesh Source: the first deformation converts only the affected Mesh Chunks,
# one-way, into Voxel Chunks (voxelised against the whole mesh set).
#
# Run: godot --headless --path test_project --script res://tests/test_mesh_source_conversion.gd

const CS := 16

var failures := 0

func check(cond: bool, msg: String) -> void:
	if not cond:
		failures += 1
		push_error("FAIL: " + msg)

# A closed axis-aligned box (12 triangles, outward-agnostic) in chunk-local space.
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

func chunk_density(chunk: Node) -> PackedByteArray:
	return chunk.get("density_data")

func idx(x: int, y: int, z: int) -> int:
	return x + y * CS + z * CS * CS

func faces_hash(chunk: Node) -> int:
	var shape: Shape3D = chunk.get_node("CollisionBody/CollisionShape").shape
	return hash(shape.get_faces()) if shape != null else 0

func _initialize() -> void:
	# A: a solid block inside one chunk.
	# B: far away, never touched.
	# C0/C1: a 16x32x16 rock column spanning two stacked chunks.  The whole column's
	#        outer shell is authored on C0 (it strays up into C1's space); C1 only
	#        holds a small closed void.  C1 alone cannot tell rock from air.
	var mesh_set: Resource = ClassDB.instantiate("TerrainMeshSet")
	mesh_set.call("set_chunk_mesh", Vector3i(0, 0, 0), make_box(Vector3(2, 2, 2), Vector3(14, 14, 14)))
	mesh_set.call("set_chunk_mesh", Vector3i(5, 0, 5), make_box(Vector3(2, 2, 2), Vector3(14, 14, 14)))
	mesh_set.call("set_chunk_mesh", Vector3i(0, 0, 3), make_box(Vector3(0, 0, 0), Vector3(16, 32, 16)))
	mesh_set.call("set_chunk_mesh", Vector3i(0, 1, 3), make_box(Vector3(4, 4, 4), Vector3(12, 12, 12)))

	var terrain: Node3D = ClassDB.instantiate("Terrain")
	terrain.set("chunk_size", CS)
	terrain.set("chunk_source", 1)
	terrain.set("terrain_mesh_set", mesh_set)
	root.add_child(terrain)
	await terrain.terrain_ready

	var container: Node = terrain.get_node("ChunkContainer")
	var a: Node = container.get_node("Chunk_0_0_0_0")
	var b: Node = container.get_node("Chunk_0_5_0_5")
	var c0: Node = container.get_node("Chunk_0_0_0_3")
	var c1: Node = container.get_node("Chunk_0_0_1_3")

	for n in [a, b, c0, c1]:
		check(n.call("is_mesh_chunk"), "%s starts as a Mesh Chunk" % n.name)

	var a_faces_before := faces_hash(a)
	var b_faces_before := faces_hash(b)

	# 1. A sphere that reaches no voxel centre converts nothing.
	#    Voxel centres sit at x.5; a sphere of radius 0.2 at integer coordinates misses them all.
	terrain.call("modify_sphere", Vector3(8, 8, 8), 0.2, 0, 1)
	check(a.call("is_mesh_chunk"), "a sphere touching no voxel centre does not convert chunk A")

	# 2. Dig into A: only A converts.
	terrain.call("modify_sphere", Vector3(8.5, 8.5, 8.5), 3.0, 0, 1)
	check(not a.call("is_mesh_chunk"), "chunk A converts to a Voxel Chunk on first edit")
	check(b.call("is_mesh_chunk"), "untouched chunk B stays authored")
	check(faces_hash(b) == b_faces_before, "chunk B's authored collision is untouched")
	check(faces_hash(a) != a_faces_before, "chunk A's surface changed after conversion + dig")

	var da := chunk_density(a)
	check(da.size() == CS * CS * CS, "converted chunk has a full density grid")
	check(da[idx(8, 8, 8)] == 0, "dug-out voxel is air")
	check(da[idx(3, 3, 3)] == 255, "rock inside the authored block stays solid")
	check(da[idx(0, 0, 0)] == 0, "space outside the authored block is air")
	var ma: PackedByteArray = a.get("material_data")
	check(ma[idx(3, 3, 3)] != 0, "solid voxels get a material (depth-based assignment)")
	check(ma[idx(8, 8, 8)] == 0 or da[idx(8, 8, 8)] == 0, "air voxels carry no density")
	check(ma[idx(0, 0, 0)] == 0, "air voxel outside the block has no material")

	# 3. Conversion is one-way and the chunk keeps working as a normal Voxel Chunk.
	terrain.call("modify_sphere", Vector3(3.5, 3.5, 3.5), 1.5, 0, 1)
	check(not a.call("is_mesh_chunk"), "chunk A stays a Voxel Chunk")
	check(chunk_density(a)[idx(3, 3, 3)] == 0, "a second edit carves the converted chunk")

	# 4. Cross-chunk classification: dig in C1, whose own mesh is only a small void.
	check(c0.call("is_mesh_chunk") and c1.call("is_mesh_chunk"), "C0 and C1 still authored before the edit")
	terrain.call("modify_sphere", Vector3(2.5, 18.5, 50.5), 1.2, 0, 1)
	check(not c1.call("is_mesh_chunk"), "chunk C1 converts when dug")
	var d1 := chunk_density(c1)
	# C1 local y=2 -> world y=18.  Rock around the dig point is solid only because C0's shell covers it.
	check(d1[idx(6, 2, 6)] == 255, "C1 rock is solid (classified using C0's mesh)")
	check(d1[idx(8, 8, 8)] == 0, "C1's authored void is air")
	check(d1[idx(2, 2, 2)] == 0, "the dug voxel is air")
	check(d1[idx(15, 15, 15)] == 255, "C1 rock near its top corner is solid")
	# C0's own volume lies below world y=16: its sphere never reached it.
	check(c0.call("is_mesh_chunk"), "C0 is not converted by an edit that only reaches C1")

	if failures > 0:
		quit(1)
		return
	print("PASS: Mesh Source conversion")
	quit(0)
