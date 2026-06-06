extends Node3D

# Simple single-sphere collision test

func _ready():
	# Create small terrain
	var terrain = Terrain.new()
	terrain.width = 2
	terrain.height = 2
	terrain.depth = 1
	terrain.chunk_size = 16
	terrain.seed = 42
	terrain.island_radius = 128.0
	add_child(terrain)

	# Camera
	var camera = Camera3D.new()
	camera.position = Vector3(16, 30, 40)
	camera.look_at(Vector3(16, 10, 16))
	add_child(camera)

	await get_tree().create_timer(0.5).timeout

	# Single test sphere
	var ball = RigidBody3D.new()

	var mesh_inst = MeshInstance3D.new()
	var sphere = SphereMesh.new()
	sphere.radius = 2.0
	mesh_inst.mesh = sphere
	ball.add_child(mesh_inst)

	var collision = CollisionShape3D.new()
	var shape = SphereShape3D.new()
	shape.radius = 2.0
	collision.shape = shape
	ball.add_child(collision)

	ball.position = Vector3(16, 50, 16)
	add_child(ball)

	print("Single sphere dropped at center")
	print("It should fall and land on the terrain!")
