## chunk_debug.gd
## Attach as a child of the Player node.
## Shows a wireframe outline of the LOD-0 chunk the player currently occupies,
## plus a floating label with chunk coordinates.
## Toggle visibility with the key set in @export below.

extends Node3D

@export var chunk_size: int  = 16
@export var toggle_key: Key  = KEY_F3
@export var line_color: Color = Color(1.0, 0.15, 0.15, 1.0)
@export var label_color: Color = Color(1.0, 1.0, 1.0, 1.0)

var _mesh_instance: MeshInstance3D = null
var _imesh: ImmediateMesh          = null
var _label: Label3D                = null
var _visible: bool                 = true
var _last_chunk: Vector3i          = Vector3i(999, 999, 999)


func _ready() -> void:
	_imesh = ImmediateMesh.new()

	_mesh_instance = MeshInstance3D.new()
	_mesh_instance.mesh = _imesh
	_mesh_instance.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF

	var mat := StandardMaterial3D.new()
	mat.shading_mode          = BaseMaterial3D.SHADING_MODE_UNSHADED
	mat.albedo_color           = line_color
	mat.no_depth_test          = true   # lines always visible through terrain
	mat.transparency           = BaseMaterial3D.TRANSPARENCY_DISABLED
	_mesh_instance.material_override = mat

	_label = Label3D.new()
	_label.billboard    = BaseMaterial3D.BILLBOARD_ENABLED
	_label.modulate     = label_color
	_label.font_size    = 24
	_label.pixel_size   = 0.04
	_label.no_depth_test = true

	get_tree().current_scene.call_deferred("add_child", _mesh_instance)
	get_tree().current_scene.call_deferred("add_child", _label)


func _exit_tree() -> void:
	if _mesh_instance and is_instance_valid(_mesh_instance):
		_mesh_instance.queue_free()
	if _label and is_instance_valid(_label):
		_label.queue_free()


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed and not event.echo:
		if event.keycode == toggle_key:
			_visible = not _visible
			if _mesh_instance:
				_mesh_instance.visible = _visible
			if _label:
				_label.visible = _visible
			get_viewport().set_input_as_handled()


func _process(_delta: float) -> void:
	if not _visible:
		return

	var pos  := global_position
	var cx   := floori(pos.x / chunk_size)
	var cy   := floori(pos.y / chunk_size)
	var cz   := floori(pos.z / chunk_size)
	var coord := Vector3i(cx, cy, cz)

	if coord == _last_chunk:
		return
	_last_chunk = coord
	_redraw(cx, cy, cz)


func _redraw(cx: int, cy: int, cz: int) -> void:
	var mn := Vector3(cx * chunk_size, cy * chunk_size, cz * chunk_size)
	var mx := mn + Vector3(chunk_size, chunk_size, chunk_size)

	_imesh.clear_surfaces()
	_imesh.surface_begin(Mesh.PRIMITIVE_LINES)

	# Bottom ring
	_seg(mn.x, mn.y, mn.z,  mx.x, mn.y, mn.z)
	_seg(mx.x, mn.y, mn.z,  mx.x, mn.y, mx.z)
	_seg(mx.x, mn.y, mx.z,  mn.x, mn.y, mx.z)
	_seg(mn.x, mn.y, mx.z,  mn.x, mn.y, mn.z)
	# Top ring
	_seg(mn.x, mx.y, mn.z,  mx.x, mx.y, mn.z)
	_seg(mx.x, mx.y, mn.z,  mx.x, mx.y, mx.z)
	_seg(mx.x, mx.y, mx.z,  mn.x, mx.y, mx.z)
	_seg(mn.x, mx.y, mx.z,  mn.x, mx.y, mn.z)
	# Vertical pillars
	_seg(mn.x, mn.y, mn.z,  mn.x, mx.y, mn.z)
	_seg(mx.x, mn.y, mn.z,  mx.x, mx.y, mn.z)
	_seg(mx.x, mn.y, mx.z,  mx.x, mx.y, mx.z)
	_seg(mn.x, mn.y, mx.z,  mn.x, mx.y, mx.z)

	_imesh.surface_end()

	# Float label at the top-centre of the chunk so it's readable from the ground
	if _label:
		_label.position = (mn + mx) * 0.5 + Vector3(0, chunk_size * 0.5, 0)
		_label.text = "Chunk (%d, %d, %d)" % [cx, cy, cz]


func _seg(x1: float, y1: float, z1: float, x2: float, y2: float, z2: float) -> void:
	_imesh.surface_add_vertex(Vector3(x1, y1, z1))
	_imesh.surface_add_vertex(Vector3(x2, y2, z2))
