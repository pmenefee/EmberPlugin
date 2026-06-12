extends Node3D

@onready var spawn_manager: Node = $SpawnPoints
@onready var player: Node3D = $Player
@onready var terrain: Terrain = $Terrain

func _ready():
	print("=== Edge Chunk Rendering Test ===\n")
	# Wait for async terrain generation to complete before spawning the player.
	# terrain_ready fires after all chunks are meshed and collision is built.
	terrain.terrain_ready.connect(_on_terrain_ready)

func _on_terrain_ready():
	print("test_edge_chunks: terrain_ready received — waiting one physics frame for collision registration")
	await get_tree().physics_frame
	print("test_edge_chunks: spawning player")

	# Wire the deform tool to the terrain node.  Both live in main.tscn now so
	# this reference serialises, but set it here as a reliable fallback.
	var deform_tool := player.get_node_or_null("TerrainDeformationTool")
	if deform_tool and deform_tool.get("terrain") == null:
		deform_tool.set("terrain", terrain)

	if spawn_manager and spawn_manager.has_method("get_spawn"):
		player.global_transform = spawn_manager.get_spawn("Spawn_Default")
	else:
		push_error("SpawnManager script not loaded on SpawnPoints node — check res://spawn_manager.gd")

	# Create a single isolated chunk - all faces should be exterior
	var edge_chunk = Terrain.new()
	edge_chunk.name = "EdgeChunkTest"
	edge_chunk.width = 1
	edge_chunk.height = 1
	edge_chunk.depth = 1
	edge_chunk.chunk_size = 16
	edge_chunk.seed = 42
	edge_chunk.island_radius = 128.0
	add_child(edge_chunk)

	await get_tree().create_timer(0.3).timeout

	print("Edge Chunk Test Results:")
	print("✓ Single chunk with no neighbors created")
	print("✓ All 6 sides should be visible")
	print("✓ No neighbor = treat as air = generate faces")
	print("")
	print("Expected behavior:")
	print("  - Top surface visible (no +Y neighbor)")
	print("  - Bottom surface visible (no -Y neighbor)")
	print("  - All 4 side surfaces visible (no X/Z neighbors)")
	print("")
	print("If you can see the terrain mesh, edge chunks work correctly!")

	# Create a grid to show corner/edge vs interior behavior
	var grid = Terrain.new()
	grid.name = "GridTest"
	grid.width = 3
	grid.height = 3
	grid.depth = 1
	grid.chunk_size = 16
	grid.seed = 42
	grid.island_radius = 128.0
	grid.position = Vector3(60, 0, 0)
	add_child(grid)

	await get_tree().create_timer(0.3).timeout

	print("\n3×3 Grid Test:")
	print("  - Corner chunks: 3 exterior sides, 3 culled")
	print("  - Edge chunks: 2 exterior sides, 4 culled")
	print("  - Center chunk: 0 exterior sides, 6 culled (if underground)")
	print("\nAll chunks should be seamlessly connected!")
