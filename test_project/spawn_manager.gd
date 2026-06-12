extends Node3D

const RAYCAST_FROM_Y := 1000.0
const RAYCAST_TO_Y := -200.0
const SURFACE_OFFSET := 5.0

var _spawns: Dictionary = {}

func _ready() -> void:
	for child in get_children():
		if child is Marker3D:
			_spawns[child.name] = child

func get_spawn(spawn_name: String) -> Transform3D:
	print("SpawnManager: registered spawns = ", _spawns.keys())
	if _spawns.has(spawn_name):
		var marker_pos: Vector3 = _spawns[spawn_name].global_position
		print("SpawnManager: marker '%s' global_position = " % spawn_name, marker_pos)
		return _surface_transform(_spawns[spawn_name].global_transform)
	if not _spawns.is_empty():
		return _surface_transform(_spawns.values()[0].global_transform)
	push_warning("SpawnManager: no spawn points registered")
	return Transform3D.IDENTITY

func get_random_spawn() -> Transform3D:
	if _spawns.is_empty():
		return Transform3D.IDENTITY
	var values = _spawns.values()
	return _surface_transform(values[randi() % values.size()].global_transform)

func get_all_names() -> Array[String]:
	var names: Array[String] = []
	for key in _spawns.keys():
		names.append(key)
	return names

func _surface_transform(marker_transform: Transform3D) -> Transform3D:
	var xz := marker_transform.origin
	var space_state: PhysicsDirectSpaceState3D = get_world_3d().direct_space_state
	var query := PhysicsRayQueryParameters3D.create(
		Vector3(xz.x, RAYCAST_FROM_Y, xz.z),
		Vector3(xz.x, RAYCAST_TO_Y, xz.z)
	)
	var hit: Dictionary = space_state.intersect_ray(query)
	var result := marker_transform
	if hit:
		result.origin = hit.position + Vector3.UP * SURFACE_OFFSET
	else:
		push_warning("SpawnManager: raycast missed terrain at X=%.1f Z=%.1f — spawning high and relying on gravity" % [xz.x, xz.z])
		result.origin.y = RAYCAST_FROM_Y
	return result
