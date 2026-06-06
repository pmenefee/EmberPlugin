extends Node3D

@export var terrain_width: int = 1
@export var terrain_height: int = 1
@export var terrain_depth: int = 1
@export var chunk_size: int = 16

const CELL_SPACING: int = 2.0
const LOD_DISTANCES = [20.0, 50.0, 100.0]  # switch points

func _ready():
	build_grid()

func build_grid():
	for x in range(terrain_width):
			for z in range(terrain_height):
				#var pos = Vector3(x, 1, z) * 2
				var chunk_world_pos = Vector3(x * chunk_size * CELL_SPACING,0,z * chunk_size * CELL_SPACING)
				build_chunk(chunk_world_pos)
	
func build_chunk(world_pos: Vector3):
	var chunk_node = Node3D.new()
	chunk_node.position = world_pos
	add_child(chunk_node)
	
	# LOD 0 — full detail (4x4x4 cells)
	build_lod(chunk_node, world_pos, 4, 0)
	# LOD 1 — medium (2x2x2 cells)
	build_lod(chunk_node, world_pos, 2, 1)
	# LOD 2 — low (1 cell, just a box)
	build_lod(chunk_node, world_pos, 1, 2)
	

func build_lod(parent: Node3D, world_pos: Vector3, grid_size: int, lod_level: int):
	var root_combiner = CSGCombiner3D.new()
	parent.add_child(root_combiner)
	
	if lod_level == 2:
		# Single box representing the entire chunk volume
		var chunk_world_size = chunk_size * CELL_SPACING
		var box = CSGBox3D.new()
		box.size = Vector3(chunk_world_size, chunk_world_size, chunk_world_size)
		box.position = Vector3(chunk_world_size, chunk_world_size, chunk_world_size) * 0.5
		box.operation = CSGShape3D.OPERATION_UNION
		root_combiner.add_child(box)
	else:	
		for x in range(chunk_size):
			for y in range(terrain_depth):
				for z in range(chunk_size):
					var pos = Vector3(x, y, z) * CELL_SPACING
					build_cell(pos, root_combiner)
				
	# Bake each chunk independently
	await get_tree().process_frame
	await get_tree().process_frame
	await get_tree().process_frame
	bake_lod_mesh(root_combiner, parent, world_pos, lod_level)
	
func build_cell(pos: Vector3, parent: Node3D, lod_level: int = 0):
	var combiner = CSGCombiner3D.new()
	combiner.position = pos
	parent.add_child(combiner)

	# Base box
	var box = CSGBox3D.new()
	box.size = Vector3(2, 2, 2)
	box.operation = CSGShape3D.OPERATION_UNION
	combiner.add_child(box)
	
	# manage other levels of LOD. 0 = furthest away
	if lod_level == 0:
		pass
	
	

func bake_lod_mesh(combiner: CSGCombiner3D, parent: Node3D, world_pos: Vector3, lod_level: int):
	var meshes = combiner.get_meshes()
	if meshes.is_empty():
		return

	var mi = MeshInstance3D.new()
	mi.mesh = meshes[1]
	mi.transform = meshes[0]
	parent.add_child(mi)

	# Set visibility ranges per LOD level
	match lod_level:
		0:
			mi.visibility_range_begin = 0.0
			mi.visibility_range_end = LOD_DISTANCES[0]
		1:
			mi.visibility_range_begin = LOD_DISTANCES[0]
			mi.visibility_range_end = LOD_DISTANCES[1]
		2:
			mi.visibility_range_begin = LOD_DISTANCES[1]
			mi.visibility_range_end = LOD_DISTANCES[2]

	mi.visibility_range_fade_mode = GeometryInstance3D.VISIBILITY_RANGE_FADE_SELF

	# Only add collision to LOD 0
	if lod_level == 0:
		var static_body = StaticBody3D.new()
		mi.add_child(static_body)
		var collision_shape = CollisionShape3D.new()
		collision_shape.shape = mi.mesh.create_trimesh_shape()
		static_body.add_child(collision_shape)

	combiner.queue_free()
	
# Concept — before building a cell face, check if the neighbor cell exists
func should_render_face(cell_pos: Vector3, face_dir: Vector3, chunk_data: Dictionary) -> bool:
	var neighbor_pos = cell_pos + face_dir
	return not chunk_data.has(neighbor_pos)  # skip face if neighbor exists
