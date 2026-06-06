extends Node3D

# Test script to demonstrate configurable island generation

func _ready():
	# Create a large island terrain
	var terrain = Terrain.new()
	terrain.name = "LargeIsland"

	# Terrain dimensions
	terrain.width = 8   # 8 chunks in X
	terrain.height = 8  # 8 chunks in Z
	terrain.depth = 3   # 3 chunks in Y (vertical)
	terrain.chunk_size = 16
	terrain.seed = 42

	# Island shape configuration
	terrain.island_radius = 512.0  # Large island (512 voxels = ~512 meters)
	terrain.island_center_x = 0.0
	terrain.island_center_z = 0.0

	add_child(terrain)

	var total_width = terrain.width * terrain.chunk_size
	var total_height = terrain.height * terrain.chunk_size

	print("=== Large Island Terrain Generated ===")
	print("Island radius: ", terrain.island_radius, " voxels")
	print("Island diameter: ~", terrain.island_radius * 2, " voxels (", terrain.island_radius * 2 / 1000.0, " km)")
	print("")
	print("Current terrain view:")
	print("  Chunks: ", terrain.width, "x", terrain.height, "x", terrain.depth)
	print("  Total size: ", total_width, "x", total_height, " voxels")
	print("  Coverage: ", total_width / 1000.0, "x", total_height / 1000.0, " km")
	print("")
	print("Terrain features:")
	print("  • Seamless chunk boundaries (continuous noise field)")
	print("  • Island shape with smooth coastal transitions")
	print("  • Multi-octave Perlin noise for natural terrain")
	print("  • Underground cave systems")
	print("  • Depth-based material layers")
	print("  • Ore vein deposits")
	print("")
	print("Note: You can change seed or island_radius and call")
	print("      terrain.regenerate_terrain() to create different islands!")

