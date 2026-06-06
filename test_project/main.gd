extends Node3D

func _ready() -> void:
	DisplayServer.window_set_mode(DisplayServer.WINDOW_MODE_FULLSCREEN)
	test_plugin()
	
func _input(event: InputEvent) -> void:
	if event.is_action_pressed("ui_quit"):
		print("I quit!")
		get_tree().quit()
		

func test_plugin()->void:

	var metadata_node = ClassDB.instantiate("WorldMetadataNode")
	if metadata_node:
		print(metadata_node.call("ping_metadata"))
		if metadata_node.has_method("is_postgres_runtime_enabled"):
			print("postgres runtime enabled: ", metadata_node.call("is_postgres_runtime_enabled"))
		else:
			print("is_postgres_runtime_enabled method not found. Rebuild/reload extension.")
	else:
		print("WorldMetadataNode class not found. Rebuild/reload extension.")

	var generator_node = ClassDB.instantiate("WorldGeneratorNode")
	if generator_node:
		print(generator_node.call("ping_generator"))
	else:
		print("WorldGeneratorNode class not found. Rebuild/reload extension.")
		
