extends SceneTree
# Mesh Source, fixed mode: assigned chunks render their authored mesh as-is and
# collide with it; unassigned coordinates stay empty; width/height/depth are ignored.
#
# Run: godot --headless --path test_project --script res://tests/test_mesh_source_fixed.gd

const CHUNK_SIZE := 16
const AUTHORED_COLOR := Color(0.25, 0.5, 0.75, 1.0)

var failures := 0

func check(cond: bool, msg: String) -> void:
	if not cond:
		failures += 1
		push_error("FAIL: " + msg)

# An indexed quad in chunk-local space at height y, spanning x0..x1 and z0..z1,
# with explicit normals, vertex colours, UVs and a surface material.
func make_quad(y: float, x0 := 0.0, x1 := 16.0, z0 := 0.0, z1 := 16.0) -> ArrayMesh:
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = PackedVector3Array([
		Vector3(x0, y, z0), Vector3(x1, y, z0), Vector3(x1, y, z1), Vector3(x0, y, z1)])
	arrays[Mesh.ARRAY_NORMAL] = PackedVector3Array([
		Vector3.UP, Vector3.UP, Vector3.UP, Vector3.UP])
	arrays[Mesh.ARRAY_COLOR] = PackedColorArray([
		AUTHORED_COLOR, AUTHORED_COLOR, AUTHORED_COLOR, AUTHORED_COLOR])
	arrays[Mesh.ARRAY_TEX_UV] = PackedVector2Array([
		Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(0, 1)])
	arrays[Mesh.ARRAY_INDEX] = PackedInt32Array([0, 2, 1, 0, 3, 2])
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(1, 0, 0)
	mesh.surface_set_material(0, mat)
	return mesh

func mesh_instance_of(chunk: Node) -> MeshInstance3D:
	for child in chunk.get_children():
		if child is MeshInstance3D and child.name != "DebugNormals":
			return child
	return null

func _initialize() -> void:
	var mesh_a := make_quad(8.0)
	var mesh_b := make_quad(4.0)
	var mesh_wide := make_quad(2.0, -4.0, 20.0)  # AABB exceeds the chunk: warn, still used

	var mesh_set: Resource = ClassDB.instantiate("TerrainMeshSet")
	mesh_set.call("set_chunk_mesh", Vector3i(0, 0, 0), mesh_a)
	mesh_set.call("set_chunk_mesh", Vector3i(1, 0, 0), mesh_b)
	mesh_set.call("set_chunk_mesh", Vector3i(0, 0, 1), mesh_wide)

	var terrain: Node3D = ClassDB.instantiate("Terrain")
	check(int(terrain.get("chunk_source")) == 0, "chunk_source defaults to Voxel (0)")
	# Deliberately large: the grid settings must be ignored in Mesh Source.
	terrain.set("width", 6)
	terrain.set("height", 6)
	terrain.set("depth", 3)
	terrain.set("chunk_size", CHUNK_SIZE)
	terrain.set("chunk_source", 1)
	terrain.set("terrain_mesh_set", mesh_set)
	root.add_child(terrain)

	await terrain.terrain_ready

	var container: Node = terrain.get_node("ChunkContainer")
	var names: Array = []
	for c in container.get_children():
		names.append(String(c.name))
	names.sort()
	check(names == ["Chunk_0_0_0_0", "Chunk_0_0_0_1", "Chunk_0_1_0_0"],
		"only assigned chunks exist, got %s" % [names])

	var chunk_a: Node3D = container.get_node_or_null("Chunk_0_0_0_0")
	if chunk_a != null:
		var mi := mesh_instance_of(chunk_a)
		check(mi != null and mi.mesh != null, "chunk A has a rendered mesh")
		if mi != null and mi.mesh != null:
			check(mi.mesh == mesh_a, "chunk A renders the authored mesh resource as-is")
			var arrays: Array = mi.mesh.surface_get_arrays(0)
			var verts: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
			var cols: PackedColorArray = arrays[Mesh.ARRAY_COLOR]
			var uvs: PackedVector2Array = arrays[Mesh.ARRAY_TEX_UV]
			var norms: PackedVector3Array = arrays[Mesh.ARRAY_NORMAL]
			var idx: PackedInt32Array = arrays[Mesh.ARRAY_INDEX]
			check(verts.size() == 4 and idx.size() == 6, "vertices and index buffer are untouched")
			# ArrayMesh stores colours as 8-bit and normals compressed, so compare with a tolerance.
			check(cols.size() == 4 and absf(cols[0].r - AUTHORED_COLOR.r) < 0.01
				and absf(cols[0].g - AUTHORED_COLOR.g) < 0.01 and absf(cols[0].b - AUTHORED_COLOR.b) < 0.01,
				"vertex colours preserved")
			check(uvs.size() == 4 and uvs[2].is_equal_approx(Vector2(1, 1)), "UVs preserved")
			check(norms.size() == 4 and norms[0].distance_to(Vector3.UP) < 0.02, "normals preserved")
			check(mi.material_override == null, "no material override: authored surface material is used")
			check(mi.mesh.surface_get_material(0) != null, "authored surface material preserved")
		var shape: Shape3D = chunk_a.get_node("CollisionBody/CollisionShape").shape
		check(shape != null and shape.get_faces().size() == 6, "collision has the quad's 2 triangles")
		check(chunk_a.position == Vector3.ZERO, "chunk A at origin")
	else:
		check(false, "chunk A missing")

	var chunk_b: Node3D = container.get_node_or_null("Chunk_0_1_0_0")
	check(chunk_b != null and chunk_b.position.is_equal_approx(Vector3(CHUNK_SIZE, 0, 0)),
		"chunk B is placed at its chunk coordinate")

	# An edit that does not reach an authored chunk leaves it exactly as authored.
	# (Edits that do reach it convert it: see test_mesh_source_conversion.gd.)
	var shape_a: Shape3D = chunk_a.get_node("CollisionBody/CollisionShape").shape
	var before: int = hash(shape_a.get_faces())
	terrain.call("modify_sphere", Vector3(200, 8, 200), 6.0, 0, 1)
	var after: int = hash(chunk_a.get_node("CollisionBody/CollisionShape").shape.get_faces())
	check(before == after, "a distant modify_sphere leaves an authored chunk untouched")
	check(chunk_a.call("is_mesh_chunk"), "chunk A is still a Mesh Chunk")

	if failures > 0:
		quit(1)
		return
	print("PASS: Mesh Source fixed mode")
	quit(0)
