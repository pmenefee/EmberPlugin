extends Node3D

# Test script to demonstrate terrain collision

func _ready():
	print("=== Terrain Collision Test ===\n")

	# Create terrain with collision
	var terrain = Terrain.new()
	terrain.name = "TerrainWithCollision"
	terrain.width = 4
	terrain.height = 4
	terrain.depth = 2
	terrain.chunk_size = 16
	terrain.seed = 100
	terrain.island_radius = 256.0
	add_child(terrain)

	await get_tree().create_timer(1.0).timeout

	print("Terrain created with collision shapes")
	print("Each chunk has:")
	print("  - StaticBody3D for physics")
	print("  - CollisionShape3D with ConcavePolygonShape3D")
	print("  - Shape matches visual mesh exactly")
	print("")

	# Create a camera to view the scene
	var camera = Camera3D.new()
	camera.position = Vector3(32, 50, 80)
	camera.look_at(Vector3(32, 20, 32))
	add_child(camera)

	# Create falling test objects
	await get_tree().create_timer(0.5).timeout

	for i in range(5):
		var rigid_body = RigidBody3D.new()
		rigid_body.name = "TestBall_" + str(i)

		# Add sphere mesh
		var mesh_instance = MeshInstance3D.new()
		var sphere_mesh = SphereMesh.new()
		sphere_mesh.radius = 1.0
		sphere_mesh.height = 2.0
		mesh_instance.mesh = sphere_mesh
		rigid_body.add_child(mesh_instance)

		# Add sphere collision
		var collision = CollisionShape3D.new()
		var sphere_shape = SphereShape3D.new()
		sphere_shape.radius = 1.0
		collision.shape = sphere_shape
		rigid_body.add_child(collision)

		# Position above terrain
		rigid_body.position = Vector3(
			20 + i * 5,
			60 + i * 3,
			30 + i * 2
		)

		add_child(rigid_body)

		await get_tree().create_timer(0.2).timeout

	print("\n5 test spheres spawned above terrain")
	print("Watch them fall and collide with the terrain!")
	print("")
	print("Collision Features:")
	print("  ✓ Accurate mesh-based collision")
	print("  ✓ Per-chunk StaticBody3D")
	print("  ✓ ConcavePolygonShape3D for complex geometry")
	print("  ✓ Physics-ready for player movement")
	print("  ✓ Works with inter-chunk culling")
