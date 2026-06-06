extends Node3D

# Edge chunk rendering verification test

func _ready():
	print("=== Edge Chunk Rendering Test ===\n")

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
