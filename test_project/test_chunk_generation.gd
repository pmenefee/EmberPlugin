extends Node3D

# Test script for Chunk generation
# This demonstrates creating chunks with caves and different materials

func _ready():
	print("=== Chunk Generation Test ===")

	# Create a single chunk at origin
	var chunk = Chunk.new()
	chunk.chunk_pos_x = 0
	chunk.chunk_pos_y = 0
	chunk.chunk_pos_z = 0
	add_child(chunk)

	print("Created chunk at (0, 0, 0)")

	# Create additional chunks to show cave system extending
	var chunk2 = Chunk.new()
	chunk2.chunk_pos_x = 1
	chunk2.chunk_pos_y = 0
	chunk2.chunk_pos_z = 0
	chunk2.position = Vector3(16, 0, 0)
	add_child(chunk2)

	var chunk3 = Chunk.new()
	chunk3.chunk_pos_x = 0
	chunk3.chunk_pos_y = 0
	chunk3.chunk_pos_z = 1
	chunk3.position = Vector3(0, 0, 16)
	add_child(chunk3)

	print("Created additional chunks for visualization")
	print("Each chunk is 16x16x16 voxels with procedural terrain and caves")
