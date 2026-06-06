extends Node3D

@export var terrain_width: int = 1
@export var terrain_height: int = 1
@export var terrain_depth: int = 1
@export var chunnk_size: int = 16

const CELL_SPACING: int = 2.0

func _ready():
	build_grid()

func build_grid():
	for x in range(terrain_width):
			for z in range(terrain_height):
				#var pos = Vector3(x, 1, z) * 2
				var chunk_world_pos = Vector3(x * chunnk_size * CELL_SPACING,0,z * chunnk_size * CELL_SPACING)
				build_chunk(chunk_world_pos)
	
func build_chunk(world_pos: Vector3):
	var root_combiner = CSGCombiner3D.new()
	root_combiner.position = world_pos
	add_child(root_combiner)
	
	for x in range(chunnk_size):
		for y in range(terrain_depth):
			for z in range(chunnk_size):
				var pos = Vector3(x, y, z) * CELL_SPACING
				build_cell(pos, root_combiner)
				
	# Bake each chunk independently
	await get_tree().process_frame
	await get_tree().process_frame
	await get_tree().process_frame
	bake_to_mesh(root_combiner, world_pos)
	
func build_cell(pos: Vector3, parent: Node3D):
	var combiner = CSGCombiner3D.new()
	combiner.position = pos
	parent.add_child(combiner)

	# Base box
	var box = CSGBox3D.new()
	box.size = Vector3(2, 2, 2)
	box.operation = CSGShape3D.OPERATION_UNION
	combiner.add_child(box)

	# Hollow center
	#var sphere = CSGSphere3D.new()
	#sphere.radius = 0.9
	#sphere.operation = CSGShape3D.OPERATION_SUBTRACTION
	#combiner.add_child(sphere)

	# Horizontal tunnel (X axis)
	#var tunnel_x = CSGCylinder3D.new()
	#tunnel_x.radius = 0.4
	#tunnel_x.height = 3.0
	#tunnel_x.operation = CSGShape3D.OPERATION_SUBTRACTION
	#tunnel_x.rotation_degrees = Vector3(0, 0, 90)
	#combiner.add_child(tunnel_x)

	# Vertical tunnel (Y axis)
	#var tunnel_y = CSGCylinder3D.new()
	#tunnel_y.radius = 0.4
	#tunnel_y.height = 3.0
	#tunnel_y.operation = CSGShape3D.OPERATION_SUBTRACTION
	#combiner.add_child(tunnel_y)

	# Depth tunnel (Z axis)
	#var tunnel_z = CSGCylinder3D.new()
	#tunnel_z.radius = 0.4
	#tunnel_z.height = 3.0
	#tunnel_z.operation = CSGShape3D.OPERATION_SUBTRACTION
	#tunnel_z.rotation_degrees = Vector3(90, 0, 0)
	#combiner.add_child(tunnel_z)

func bake_to_mesh(combiner: CSGCombiner3D, world_pos: Vector3):
	var meshes = combiner.get_meshes()
	print("Chunk at ", world_pos, " — mesh array size: ", meshes.size())
	if meshes.is_empty():
		print("ERROR: No meshes returned for chunk at ", world_pos)
		return
		
	var mi = MeshInstance3D.new()
	mi.mesh = meshes[1]
	mi.transform = meshes[0]
	mi.position = world_pos
	add_child(mi)
	combiner.queue_free()
	print("Chunk baked at ", world_pos)
