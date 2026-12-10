extends SceneTree
# Regression guard: the Voxel Source (Marching Cubes) must keep producing
# byte-identical chunk surfaces.  Builds a small fixed-grid Terrain, then
# compares a per-chunk hash of the collision faces (which are the mesh
# vertices) against tests/golden/voxel_source_fixed_2x1x2.txt.
#
# Run:    godot --headless --path test_project --script res://tests/test_voxel_source_snapshot.gd
# Update: set EMBER_UPDATE_GOLDEN=1 to (re)write the golden file.

const GOLDEN := "res://tests/golden/voxel_source_fixed_2x1x2.txt"

func _initialize() -> void:
	var terrain: Node3D = ClassDB.instantiate("Terrain")
	terrain.set("width", 2)
	terrain.set("height", 2)
	terrain.set("depth", 1)
	terrain.set("seed", 12345)
	terrain.set("chunk_size", 16)
	root.add_child(terrain)

	await terrain.terrain_ready

	var lines := PackedStringArray()
	var container: Node = terrain.get_node("ChunkContainer")
	var names: Array = []
	for c in container.get_children():
		names.append(String(c.name))
	names.sort()
	for n in names:
		var chunk: Node = container.get_node(n)
		var shape: Shape3D = chunk.get_node("CollisionBody/CollisionShape").shape
		var faces: PackedVector3Array = shape.get_faces() if shape != null else PackedVector3Array()
		var surfaces := 0
		for child in chunk.get_children():
			if child is MeshInstance3D and child.mesh != null:
				surfaces += child.mesh.get_surface_count()
		lines.append("%s faces=%d hash=%d surfaces=%d" % [n, faces.size(), hash(faces), surfaces])

	var actual := "\n".join(lines) + "\n"
	print(actual)

	if lines.size() != 4:
		push_error("expected 4 chunks, got %d" % lines.size())
		quit(1)
		return

	var golden_path := ProjectSettings.globalize_path(GOLDEN)
	if OS.get_environment("EMBER_UPDATE_GOLDEN") == "1":
		DirAccess.make_dir_recursive_absolute(golden_path.get_base_dir())
		var out := FileAccess.open(golden_path, FileAccess.WRITE)
		out.store_string(actual)
		out.close()
		print("golden written: ", golden_path)
		quit(0)
		return

	if not FileAccess.file_exists(golden_path):
		push_error("golden file missing: " + golden_path)
		quit(1)
		return
	var expected := FileAccess.get_file_as_string(golden_path)
	if expected != actual:
		push_error("Voxel Source output changed.\n--- expected ---\n" + expected + "--- actual ---\n" + actual)
		quit(1)
		return

	print("PASS: Voxel Source output unchanged")
	quit(0)
