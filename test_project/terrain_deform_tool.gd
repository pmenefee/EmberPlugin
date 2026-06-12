## terrain_deform_tool.gd
## Add as a child Node3D of the Player.
## Inspector: drag the Terrain node into the "Terrain" slot.
## Scroll wheel       → change deformation radius
## Ctrl + scroll wheel → change max reach distance

extends Node3D

@export var terrain: Node      = null
@export var radius: float      = 2.0
@export var max_reach: float   = 8.0

@export_group("Radius limits")
@export var radius_min: float  = 0.5
@export var radius_max: float  = 10.0
@export var radius_step: float = 0.5

@export_group("Reach limits")
@export var reach_min: float   = 4.0
@export var reach_max: float   = 20.0
@export var reach_step: float  = 1.0

var _camera: Camera3D       = null
var _cursor: MeshInstance3D = null
var _hud_canvas: CanvasLayer = null
var _hud_label: Label        = null
var _hit_pos: Vector3        = Vector3.ZERO
var _is_hitting: bool        = false

func _ready() -> void:
	_camera = get_node_or_null("../camera_mount/Camera3D")
	if _camera == null:
		push_warning("TerrainDeformTool: Camera3D not found at ../camera_mount/Camera3D")

	if terrain == null:
		terrain = _find_terrain(get_tree().current_scene)
	if terrain == null:
		push_warning("TerrainDeformTool: no Terrain found — assign in Inspector or add a Terrain node")

	_build_cursor()
	_build_hud()

func _find_terrain(node: Node) -> Node:
	if node == null:
		return null
	if node.get_class() == "Terrain":
		return node
	for child in node.get_children():
		var found := _find_terrain(child)
		if found != null:
			return found
	return null

func _build_cursor() -> void:
	_cursor = MeshInstance3D.new()

	var sphere := SphereMesh.new()
	sphere.radius = 1.0
	sphere.height = 2.0
	sphere.radial_segments = 12
	sphere.rings = 6
	_cursor.mesh = sphere

	var mat := StandardMaterial3D.new()
	mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.transparency  = BaseMaterial3D.TRANSPARENCY_ALPHA
	mat.albedo_color  = Color(1.0, 0.55, 0.0, 0.28)
	mat.cull_mode     = BaseMaterial3D.CULL_DISABLED
	_cursor.material_override = mat
	_cursor.visible = false

	get_tree().current_scene.call_deferred("add_child", _cursor)

func _build_hud() -> void:
	_hud_canvas = CanvasLayer.new()

	_hud_label = Label.new()
	_hud_label.anchor_left   = 0.0
	_hud_label.anchor_top    = 1.0
	_hud_label.anchor_right  = 0.0
	_hud_label.anchor_bottom = 1.0
	_hud_label.offset_left   = 16.0
	_hud_label.offset_top    = -56.0
	_hud_label.offset_right  = 320.0
	_hud_label.offset_bottom = -16.0
	_hud_label.add_theme_font_size_override("font_size", 16)

	_hud_canvas.add_child(_hud_label)
	get_tree().current_scene.call_deferred("add_child", _hud_canvas)
	_update_hud()

func _update_hud() -> void:
	if _hud_label:
		_hud_label.text = "Radius: %.1f  (scroll)\nReach: %.1f  (Ctrl+scroll)" % [radius, max_reach]

func _exit_tree() -> void:
	if _cursor and is_instance_valid(_cursor):
		_cursor.queue_free()
	if _hud_canvas and is_instance_valid(_hud_canvas):
		_hud_canvas.queue_free()

func _physics_process(_delta: float) -> void:
	if _camera == null:
		_camera = get_node_or_null("../camera_mount/Camera3D")
		return
	if _cursor == null or not is_instance_valid(_cursor):
		return

	var space  := get_world_3d().direct_space_state
	var origin := _camera.global_position
	var fwd    := -_camera.global_transform.basis.z
	var query  := PhysicsRayQueryParameters3D.create(origin, origin + fwd * max_reach)
	var hit    := space.intersect_ray(query)

	if hit:
		_is_hitting = true
		_hit_pos    = hit.position
		_cursor.global_position = _hit_pos
		_cursor.scale = Vector3.ONE * radius
		_cursor.visible = true
	else:
		_is_hitting  = false
		_cursor.visible = false

func _input(event: InputEvent) -> void:
	if not (event is InputEventMouseButton) or not event.pressed:
		return

	match event.button_index:
		MOUSE_BUTTON_WHEEL_UP:
			if event.ctrl_pressed:
				max_reach = clampf(max_reach + reach_step, reach_min, reach_max)
			else:
				radius = clampf(radius + radius_step, radius_min, radius_max)
			_update_hud()
			get_viewport().set_input_as_handled()
			return
		MOUSE_BUTTON_WHEEL_DOWN:
			if event.ctrl_pressed:
				max_reach = clampf(max_reach - reach_step, reach_min, reach_max)
			else:
				radius = clampf(radius - radius_step, radius_min, radius_max)
			_update_hud()
			get_viewport().set_input_as_handled()
			return

	if terrain == null:
		push_warning("TerrainDeformTool: no Terrain assigned — drag it into the Inspector")
		return
	if not _is_hitting:
		return

	match event.button_index:
		MOUSE_BUTTON_LEFT:
			terrain.modify_sphere(_hit_pos, radius, 0, 0)
			get_viewport().set_input_as_handled()
		MOUSE_BUTTON_RIGHT:
			terrain.modify_sphere(_hit_pos, radius, 255, 1)
			get_viewport().set_input_as_handled()
