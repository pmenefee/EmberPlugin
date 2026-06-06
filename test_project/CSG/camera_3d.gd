extends Camera3D

@export var use_camera_controller: bool = false
@export var move_speed: float = 10.0
@export var fast_speed: float = 30.0  # held with Shift
@export var look_sensitivity: float = 0.003
@export var zoom_speed: float = 2.0

var _looking: bool = false

func _ready():
	if use_camera_controller == false:
		queue_free()
	
	Input.mouse_mode = Input.MOUSE_MODE_CAPTURED if _looking else Input.MOUSE_MODE_VISIBLE

func _unhandled_input(event: InputEvent):
	# Right mouse button — toggle mouse look
	if event is InputEventMouseButton:
		if event.button_index == MOUSE_BUTTON_RIGHT:
			_looking = event.pressed
			Input.mouse_mode = Input.MOUSE_MODE_CAPTURED if _looking else Input.MOUSE_MODE_VISIBLE

		# MMB scroll — zoom (move forward/back along local Z)
		elif event.button_index == MOUSE_BUTTON_WHEEL_UP:
			position -= basis.z * zoom_speed
		elif event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			position += basis.z * zoom_speed

	# Mouse motion — look around while RMB held
	if event is InputEventMouseMotion and _looking:
		rotate_y(-event.relative.x * look_sensitivity)
		rotate_object_local(Vector3.RIGHT, -event.relative.y * look_sensitivity)
		# Clamp pitch to avoid flipping
		var euler = rotation
		euler.x = clamp(euler.x, deg_to_rad(-89), deg_to_rad(89))
		rotation = euler

func _process(delta: float):
	if Input.is_key_pressed(KEY_ESCAPE):
		get_tree().quit()
		
	if not _looking:
		return

	var speed = fast_speed if Input.is_key_pressed(KEY_SHIFT) else move_speed
	var direction = Vector3.ZERO

	if Input.is_key_pressed(KEY_W):
		direction -= basis.z
	if Input.is_key_pressed(KEY_S):
		direction += basis.z
	if Input.is_key_pressed(KEY_A):
		direction -= basis.x
	if Input.is_key_pressed(KEY_D):
		direction += basis.x
	if Input.is_key_pressed(KEY_E):
		direction += basis.y
	if Input.is_key_pressed(KEY_Q):
		direction -= basis.y
	

	if direction != Vector3.ZERO:
		position += direction.normalized() * speed * delta
